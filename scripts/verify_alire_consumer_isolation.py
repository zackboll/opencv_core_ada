#!/usr/bin/env python3
"""Verify that a clean external Alire consumer is isolated from the checkout.

CORE-COMPAT-510-001-R1. Reads the evidence retained by
qualify_alire_consumer.sh and fails closed unless:

* the Alire solution is complete, opencv_core is pinned to the exported
  snapshot, and opencv is a resolved release (nothing missing, forbidden or
  unsatisfiable);
* every GPR project in the resolved tree (gprinspect) lives in the consumer
  work directory, and no project/source/object search path or path-valued
  project attribute references the development checkout;
* the generated OpenCV install configuration includes and links OpenCV from
  outside the checkout;
* no runtime-loader dependency (needed library, RPATH/RUNPATH, LC_RPATH,
  install name) of the executable or production shim is in the checkout, and
  the OpenCV Core library linked has the expected version;
* the consumer ran and reported the expected native OpenCV version;
* dependency, include, library and loader search variables in the consumer
  environment do not reference the checkout.

Runner metadata is not a dependency path. GITHUB_WORKSPACE, PWD, OLDPWD,
`_` and similar are recorded but not rejected. A PATH entry inside the
checkout is accepted only when it is the directory of the recorded Alire
executable (a tool location); any other such PATH entry is rejected.

CORE-COMPAT-510-001-R2: containment is decided by filesystem identity, not
spelling. Hosted macOS GPRinspect reported the GNAT toolchain as
/users/runner/... while the tools themselves resolved it as /Users/runner/...;
both name one directory on a case-insensitive volume. Each path is resolved
component by component: existing components through realpath (symbolic links
and `..` follow the kernel), and containment means that the (device, inode)
identity of an authorized or prohibited root is the resolved path or one of
its ancestors. Nothing is case-folded and no string prefix is compared, so a
case-distinct directory on a case-sensitive volume, a similarly named
sibling, a symbolic link into the checkout and a `..` escape are all judged
by what the filesystem actually resolves. A path that does not exist is
accepted only as a GPR search path (GPR tools skip absent search
directories), only when its deepest existing ancestor is inside an
authorized root, and never when `..` follows a missing component (ambiguous).
Project files, project directories and path attributes must exist; dangling
or looping links are rejected. Toolchain roots must provide bin/gnat or
bin/gprbuild and may not contain HOME, the checkout or the consumer.
"""

import argparse
import json
import os
from pathlib import Path
import re
import sys

SEARCH_VARIABLES = (
    "PKG_CONFIG_PATH", "PKG_CONFIG_LIBDIR", "GPR_PROJECT_PATH",
    "ADA_PROJECT_PATH", "ADA_INCLUDE_PATH", "ADA_OBJECTS_PATH",
    "LIBRARY_PATH", "CPATH", "C_INCLUDE_PATH", "CPLUS_INCLUDE_PATH",
    "LD_LIBRARY_PATH", "LD_PRELOAD", "DYLD_LIBRARY_PATH",
    "DYLD_FALLBACK_LIBRARY_PATH", "DYLD_INSERT_LIBRARIES",
    "DYLD_FRAMEWORK_PATH")
METADATA_VARIABLES = ("GITHUB_WORKSPACE", "GITHUB_ACTION_PATH", "RUNNER_WORKSPACE",
                      "PWD", "OLDPWD", "_", "HOME", "INIT_CWD")
PATH_ATTRIBUTES = ("Project_Dir", "Source_Dirs", "Object_Dir", "Library_Dir",
                   "Library_Ali_Dir", "Exec_Dir", "Library_Src_Dir")
SEARCH_KEYS = ("project-search-paths", "source-search-paths", "object-search-paths")
TOOLCHAIN_PROGRAMS = ("gnat", "gprbuild")
# Absolute path tokens in compiler, linker and loader output, including the
# path of -I/-L switches and comma-separated -Wl, arguments.
PATH_TOKEN = re.compile(r"(?:^|(?<=[\s'\"(=,;:\[]))(?:-[IL])?(/[^\s'\"(),;:<>\[\]=]+)",
                        re.M)


class IsolationError(ValueError):
    """The consumer evidence references the checkout or is incomplete."""


def require(condition, message):
    if not condition:
        raise IsolationError(message)


class Location:
    """A path as the filesystem resolves it.

    EXISTING is the canonical deepest existing directory or file, CHAIN the
    (device, inode) identities of EXISTING and each of its ancestors, MISSING
    the trailing components that do not exist.
    """

    __slots__ = ("text", "existing", "chain", "missing")

    def __init__(self, text, existing, chain, missing):
        self.text, self.existing, self.chain, self.missing = text, existing, chain, missing

    @property
    def exists(self):
        return not self.missing

    @property
    def identity(self):
        return self.chain[0]

    def within(self, tree):
        """True when TREE's directory is this location or an ancestor of it."""
        return tree.identity in self.chain


def identity_chain(directory, text):
    chain = []
    current = directory
    while True:
        try:
            status = os.stat(current)
        except OSError as exc:
            raise IsolationError(f"path does not resolve: {text} ({exc})") from None
        chain.append((status.st_dev, status.st_ino))
        parent = os.path.dirname(current)
        if parent == current:
            return tuple(chain)
        current = parent


def locate(text, base=None, lenient=False):
    """Resolve TEXT (relative to BASE) through the filesystem.

    Existing components are resolved with realpath, so symbolic links and
    `..` follow the kernel. Once a component is missing nothing below it can
    be resolved; a later `..` is then ambiguous and rejected, and a dangling
    or looping link is rejected. LENIENT is used only to ask whether a path
    could reach a prohibited checkout: there a missing component is removed
    lexically by `..`, and an unresolvable link is treated as missing (it
    cannot reach anything), so the existing prefix is still checked.
    """
    path = str(text)
    if not path.startswith("/"):
        require(base is not None, f"relative path has no base directory: {text!r}")
        path = os.path.join(str(base), path)
    existing, missing = "/", []
    for part in path.split("/"):
        if part in ("", "."):
            continue
        if part == "..":
            if missing:
                require(lenient, f"ambiguous path: '..' follows the missing component "
                                 f"{missing[-1]!r} in {text}")
                missing.pop()
            else:
                existing = os.path.dirname(existing)
            continue
        if missing:
            missing.append(part)
            continue
        candidate = os.path.join(existing, part)
        if os.path.lexists(candidate):
            try:
                existing = os.path.realpath(candidate, strict=True)
            except (OSError, RuntimeError) as exc:
                require(lenient, f"path does not resolve: {text} ({exc})")
                missing.append(part)
        else:
            missing.append(part)
    return Location(str(text), existing, identity_chain(existing, text), tuple(missing))


class Tree:
    """An existing directory identified by its filesystem identity."""

    def __init__(self, label, path):
        location = locate(path)
        require(location.exists, f"{label} does not exist: {path}")
        require(os.path.isdir(location.existing), f"{label} is not a directory: {path}")
        self.label, self.path, self.location = label, str(path), location
        self.canonical = location.existing
        self.identity = location.identity


def mentions(text, checkout):
    """True when TEXT names CHECKOUT itself or a path below it."""
    root = re.escape(str(checkout).rstrip("/"))
    return re.search(root + r"(?=/|$|[\s:;'\",)\]])", text) is not None


def mentions_any(text, checkouts):
    return any(mentions(text, spelling)
               for checkout in checkouts for spelling in (checkout.path, checkout.canonical))


def reject_checkout(text, checkouts, what, base=None):
    """TEXT must name no checkout, by spelling or by filesystem identity."""
    joined = text if base is None or str(text).startswith("/") else os.path.join(base, text)
    require(not mentions_any(joined, checkouts),
            f"{what} references the development checkout: {text}")
    location = locate(text, base, lenient=True)
    for checkout in checkouts:
        require(not location.within(checkout),
                f"{what} references the development checkout: {text}")
    return location


def reject_checkout_tokens(text, checkouts, what):
    """No absolute path token in TEXT may resolve into a checkout."""
    require(not mentions_any(text, checkouts), f"{what} references the development checkout")
    for match in PATH_TOKEN.finditer(text):
        reject_checkout(match.group(1), checkouts, what)


def require_authorized(text, checkouts, roots, what):
    """TEXT is outside every checkout and resolves inside one of ROOTS."""
    reject_checkout(text, checkouts, what)
    location = locate(text)
    require(any(location.within(root) for root in roots),
            f"{what} outside the consumer and toolchain: {text}")
    return location


def parse_environment(text):
    environment = {}
    for line in text.splitlines():
        name, separator, value = line.partition("=")
        if separator and re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]*", name):
            environment[name] = value
    return environment


def verify_environment(environment, checkouts, alire):
    """Reject dependency search paths into the checkout; record metadata."""
    for name in SEARCH_VARIABLES:
        for entry in environment.get(name, "").split(":"):
            if not entry:
                continue
            require(entry.startswith("/"),
                    f"environment {name} has an unresolved relative entry: {entry}")
            reject_checkout(entry, checkouts, f"environment {name}")
    tool_dir = locate(os.path.dirname(str(alire))) if alire else None
    for entry in environment.get("PATH", "").split(":"):
        if not entry:
            continue
        require(entry.startswith("/"),
                f"environment PATH has an unresolved relative entry: {entry}")
        location = path_entry(entry)
        if mentions_any(entry, checkouts) or (
                location is not None and any(location.within(c) for c in checkouts)):
            require(tool_dir is not None and location is not None and location.exists
                    and location.identity == tool_dir.identity,
                    f"environment PATH resolves tools from the development checkout: {entry}")
    return sorted(name for name in METADATA_VARIABLES
                  if mentions_any(environment.get(name, ""), checkouts))


def path_entry(entry):
    """A PATH entry's location, or None when it cannot resolve to anything.

    A dangling or looping PATH entry cannot supply tools, so it is inert;
    its spelling is still checked against the checkout by the caller.
    """
    try:
        return locate(entry, lenient=True)
    except IsolationError:
        return None


def path_entries(environment):
    entries = []
    for entry in environment.get("PATH", "").split(":"):
        if entry.startswith("/"):
            location = path_entry(entry)
            if location is not None and location.exists:
                entries.append(location.identity)
    return entries


def verify_toolchains(toolchains, environment, checkouts, work):
    """Independently identified compiler roots, never a broad parent.

    Each root must exist, provide an executable bin/gnat or bin/gprbuild,
    have that bin directory on the consumer PATH, and contain neither HOME,
    a prohibited checkout nor the consumer work directory.
    """
    require(toolchains, "no toolchain root was identified")
    home = environment.get("HOME", "")
    home = locate(home, lenient=True) if home.startswith("/") else None
    on_path = path_entries(environment)
    roots = []
    for path in toolchains:
        root = Tree("toolchain root", path)
        for checkout in checkouts:
            require(not root.location.within(checkout),
                    f"toolchain root is inside the development checkout: {path}")
            require(not checkout.location.within(root),
                    f"toolchain root contains the development checkout: {path}")
        require(not work.location.within(root),
                f"toolchain root contains the consumer: {path}")
        require(home is None or root.identity not in home.chain,
                f"toolchain root contains HOME: {path}")
        programs = [name for name in TOOLCHAIN_PROGRAMS
                    if os.path.isfile(os.path.join(root.canonical, "bin", name))
                    and os.access(os.path.join(root.canonical, "bin", name), os.X_OK)]
        require(programs, f"toolchain root provides no bin/gnat or bin/gprbuild: {path}")
        bin_dir = locate(os.path.join(root.canonical, "bin"))
        require(bin_dir.identity in on_path,
                f"toolchain root bin directory is not on the consumer PATH: {path}")
        roots.append(root)
    return roots


def verify_solution(text, snapshot, consumer):
    """Alire resolution is complete with opencv_core pinned to SNAPSHOT."""
    require("Dependencies (solution):" in text, "Alire solution section missing")
    for marker in ("Dependencies (missing)", "Dependencies (forbidden)",
                   "Dependencies (external)", "unsatisfiable", "No solving attempted"):
        require(marker not in text, f"incomplete Alire dependency solution: {marker}")
    solution = text.split("Dependencies (solution):", 1)[1]
    solution = solution.split("Dependencies (graph):", 1)[0]
    releases = {}
    for line in solution.splitlines():
        match = re.match(r"\s+([a-z0-9_]+)=(\S+)", line)
        if match:
            releases[match.group(1)] = (match.group(2), line.strip())
    require("opencv_core" in releases and "(pinned)" in releases["opencv_core"][1],
            "opencv_core is not resolved as a pinned dependency")
    require("opencv" in releases, "opencv system dependency is not resolved")
    pins = text.split("Pins (direct):", 1)[1] if "Pins (direct):" in text else ""
    pin = re.search(r"opencv_core\s*=\s*\{\s*path\s*=\s*'([^']+)'", pins)
    require(pin is not None, "opencv_core path pin missing")
    pinned = locate(pin.group(1), consumer)
    require(pinned.exists and pinned.identity == snapshot.identity,
            f"opencv_core pinned to {pin.group(1)}, not the exported snapshot")
    return {name: version for name, (version, _) in releases.items()}


def text_field(record, key, what):
    value = record.get(key) if isinstance(record, dict) else None
    require(isinstance(value, str) and value, f"gprinspect {what} lacks {key}")
    return value


def verify_projects(inspect, work, checkouts, toolchains):
    """Every project and path in the resolved GPR tree is outside the checkout.

    Project files, project directories and path-valued attributes must exist
    inside the consumer work directory. Project, source and object search
    paths must be inside the consumer or an identified toolchain root; a
    search path may be absent (GPR tools skip it) only below an existing
    authorized directory.
    """
    projects = inspect.get("projects")
    require(isinstance(projects, list) and projects, "gprinspect reported no projects")
    names = set()
    for item in projects:
        project = item.get("project") if isinstance(item, dict) else None
        name = text_field(project, "name", "project")
        names.add(name.lower())
        for key in ("file-name", "directory"):
            path = text_field(project, key, f"project {name}")
            location = require_authorized(path, checkouts, (work,),
                                          f"GPR project {name} {key}")
            require(location.exists, f"GPR project {name} {key} does not exist: {path}")
        directory = locate(project["directory"])
        for attribute in item.get("attributes", []):
            if attribute.get("name") not in PATH_ATTRIBUTES:
                continue
            values = attribute.get("values") or [attribute.get("value", "")]
            for value in values:
                what = f"GPR {name} {attribute['name']}"
                require(isinstance(value, str) and value, f"{what} is empty")
                reject_checkout(value, checkouts, what, directory.existing)
                location = locate(value, directory.existing)
                require(location.exists, f"{what} does not exist: {value}")
                require(location.within(work),
                        f"{what} outside the consumer and toolchain: {value}")
    require({"core_consumer", "opencv_core", "opencv_core_shim"} <= names,
            "resolved GPR tree lacks core_consumer, opencv_core and opencv_core_shim")
    tree = inspect.get("tree")
    require(isinstance(tree, dict), "gprinspect reported no resolved tree")
    roots = (work, *toolchains)
    for key in SEARCH_KEYS:
        paths = tree.get(key)
        require(isinstance(paths, list) and paths, f"gprinspect reported no {key}")
        for path in paths:
            require(isinstance(path, str) and path.startswith("/"),
                    f"GPR {key} entry is not an absolute path: {path!r}")
            require_authorized(path, checkouts, roots, f"GPR {key}")
    return sorted(names)


def verify_install_config(text, checkouts):
    """Generated configure_opencv.sh output: include and library switches."""
    for name in ("Include_Switch", "Library_Search_Switch"):
        match = re.search(name + r'\s*:=\s*"([^"]*)"', text)
        require(match is not None, f"opencv_core_install.gpr lacks {name}")
        reject_checkout_tokens(match.group(1), checkouts, name)


def verify_linkage(text, checkouts, opencv_version):
    """Loader evidence for the executable and the production shim.

    Absolute entries are resolved directly; macOS @loader_path and
    @executable_path and ELF $ORIGIN entries are resolved from the directory
    of the object whose `PATH:` header line precedes them.
    """
    require(text.strip(), "linkage evidence is empty")
    origin = None
    for line in text.splitlines():
        what = f"runtime loader dependency ({line.strip()})"
        reject_checkout_tokens(line, checkouts, what)
        header = re.fullmatch(r"(/\S.*):", line)
        if header:
            origin = os.path.dirname(header.group(1))
        for relative in re.findall(
                r"(?:@loader_path|@executable_path|\$ORIGIN|\$\{ORIGIN\})(/[^\s:;\]]*)?", line):
            require(origin is not None, f"{what} has no originating object")
            reject_checkout("." + relative, checkouts, what, origin)
    major, minor = (int(part) for part in opencv_version.split(".")[:2])
    accepted = {f"{major}{minor:02d}", f"{major}{minor}"}
    linked = re.findall(r"libopencv_core\.(?:so\.(\d+)|(\d+)\.dylib)", text)
    require(linked, f"consumer does not link OpenCV Core {opencv_version}")
    for so_number, dylib_number in linked:
        number = so_number or dylib_number
        require(number in accepted,
                f"consumer links OpenCV Core {number}, expected {opencv_version}")


def verify_run(text, opencv_version):
    require(re.search(r"^PASS core consumer$", text, re.M) is not None,
            "consumer did not report PASS")
    match = re.search(r"^OpenCV (\S+)$", text, re.M)
    require(match is not None, "consumer did not report its native OpenCV version")
    require(match.group(1) == opencv_version,
            f"consumer ran against OpenCV {match.group(1)}, expected {opencv_version}")


def verify(evidence, checkouts, work, opencv_version, alire=None, toolchains=()):
    """Verify retained evidence against the live filesystem.

    CHECKOUTS are the prohibited development and qualification checkouts
    (a single path is accepted). WORK is the consumer work directory holding
    core_consumer/ and the exported opencv_core/ snapshot. TOOLCHAINS are the
    compiler roots identified independently from `command -v gnat gprbuild`.
    """
    evidence = Path(evidence)
    if isinstance(checkouts, (str, os.PathLike)):
        checkouts = (checkouts,)
    require(checkouts, "no prohibited checkout was given")

    def read(name):
        return (evidence / name).read_text(encoding="utf-8")

    prohibited = [Tree("development checkout", path) for path in checkouts]
    work = Tree("consumer work directory", work)
    for checkout in prohibited:
        require(not work.location.within(checkout) and not checkout.location.within(work),
                f"consumer work directory and development checkout overlap: {checkout.path}")
    snapshot = Tree("exported candidate snapshot", os.path.join(work.canonical, "opencv_core"))
    consumer = Tree("consumer crate", os.path.join(work.canonical, "core_consumer"))
    environment = parse_environment(read("environment.txt"))
    metadata = verify_environment(environment, prohibited, alire)
    roots = verify_toolchains(toolchains, environment, prohibited, work)
    solution = verify_solution(read("solution.txt"), snapshot, consumer.canonical)
    projects = verify_projects(json.loads(read("gprinspect.json")), work, prohibited, roots)
    verify_install_config(read("opencv_core_install.gpr"), prohibited)
    verify_linkage(read("linkage.txt"), prohibited, opencv_version)
    verify_run(read("run.log"), opencv_version)
    reject_checkout_tokens(read("build.log"), prohibited, "build log")
    return {"solution": solution, "projects": projects,
            "toolchains": sorted(root.canonical for root in roots),
            "metadata_referencing_checkout": metadata}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--evidence", required=True, type=Path)
    parser.add_argument("--checkout", required=True, action="append",
                        help="prohibited development or qualification checkout (repeatable)")
    parser.add_argument("--work", required=True)
    parser.add_argument("--opencv-version", required=True)
    parser.add_argument("--alire", help="Alire executable used for the consumer")
    parser.add_argument("--toolchain", action="append", default=[],
                        help="allowed toolchain root (repeatable)")
    args = parser.parse_args()
    try:
        result = verify(args.evidence, args.checkout, args.work, args.opencv_version,
                        args.alire, args.toolchain)
    except (OSError, KeyError, ValueError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1
    (args.evidence / "isolation.json").write_text(
        json.dumps(result, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    print("PASS Alire consumer isolation:", json.dumps(result, sort_keys=True))
    return 0


if __name__ == "__main__":
    sys.exit(main())

