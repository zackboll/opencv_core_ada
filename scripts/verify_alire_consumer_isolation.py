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
"""

import argparse
import json
from pathlib import Path, PurePosixPath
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


class IsolationError(ValueError):
    """The consumer evidence references the checkout or is incomplete."""


def require(condition, message):
    if not condition:
        raise IsolationError(message)


def inside(path, directory):
    path = PurePosixPath(str(path).rstrip("/") or "/")
    directory = PurePosixPath(str(directory).rstrip("/") or "/")
    return path == directory or directory in path.parents


def mentions(text, checkout):
    """True when TEXT names CHECKOUT itself or a path below it."""
    root = re.escape(str(checkout).rstrip("/"))
    return re.search(root + r"(?=/|$|[\s:;'\",)\]])", text) is not None


def parse_environment(text):
    environment = {}
    for line in text.splitlines():
        name, separator, value = line.partition("=")
        if separator and re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]*", name):
            environment[name] = value
    return environment


def verify_environment(environment, checkout, alire):
    """Reject dependency search paths into the checkout; record metadata."""
    for name in SEARCH_VARIABLES:
        for entry in environment.get(name, "").split(":"):
            require(not entry or not mentions(entry, checkout),
                    f"environment {name} references the development checkout: {entry}")
    tool_dirs = {str(PurePosixPath(alire).parent)} if alire else set()
    for entry in environment.get("PATH", "").split(":"):
        if entry and mentions(entry, checkout):
            require(entry.rstrip("/") in tool_dirs,
                    f"environment PATH resolves tools from the development checkout: {entry}")
    return sorted(name for name in METADATA_VARIABLES
                  if mentions(environment.get(name, ""), checkout))


def verify_solution(text, snapshot):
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
    require(pin.group(1).rstrip("/") in ("../opencv_core", str(snapshot).rstrip("/")),
            f"opencv_core pinned to {pin.group(1)}, not the exported snapshot")
    return {name: version for name, (version, _) in releases.items()}


def verify_projects(inspect, work, checkout, toolchains):
    """Every project and path in the resolved GPR tree is outside the checkout."""
    projects = inspect.get("projects", [])
    require(projects, "gprinspect reported no projects")
    names = set()
    for item in projects:
        project = item["project"]
        names.add(project["name"].lower())
        file_name = project["file-name"]
        require(not mentions(file_name, checkout) and inside(file_name, work),
                f"GPR project {project['name']} resolved from {file_name}")
        for attribute in item.get("attributes", []):
            if attribute.get("name") not in PATH_ATTRIBUTES:
                continue
            values = attribute.get("values") or [attribute.get("value", "")]
            for value in values:
                path = value if value.startswith("/") else str(
                    PurePosixPath(project["directory"]) / value)
                require(not mentions(path, checkout),
                        f"GPR {project['name']} {attribute['name']} references the "
                        f"development checkout: {value}")
    require({"opencv_core", "opencv_core_shim"} <= names,
            "resolved GPR tree lacks opencv_core and opencv_core_shim")
    for key in ("project-search-paths", "source-search-paths", "object-search-paths"):
        for path in inspect.get("tree", {}).get(key, []):
            require(not mentions(path, checkout),
                    f"GPR {key} references the development checkout: {path}")
            require(inside(path, work) or any(inside(path, t) for t in toolchains),
                    f"GPR {key} outside the consumer and toolchain: {path}")
    return sorted(names)



def verify_install_config(text, checkout):
    """Generated configure_opencv.sh output: include and library switches."""
    for name in ("Include_Switch", "Library_Search_Switch"):
        match = re.search(name + r'\s*:=\s*"([^"]*)"', text)
        require(match is not None, f"opencv_core_install.gpr lacks {name}")
        require(not mentions(match.group(1), checkout),
                f"{name} references the development checkout: {match.group(1)}")


def verify_linkage(text, checkout, opencv_version):
    """Loader evidence for the executable and the production shim."""
    require(text.strip(), "linkage evidence is empty")
    for line in text.splitlines():
        require(not mentions(line, checkout),
                f"runtime loader dependency on the development checkout: {line.strip()}")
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


def verify(evidence, checkout, work, opencv_version, alire=None, toolchains=()):
    evidence = Path(evidence)

    def read(name):
        return (evidence / name).read_text(encoding="utf-8")

    solution = verify_solution(read("solution.txt"), Path(work) / "opencv_core")
    projects = verify_projects(json.loads(read("gprinspect.json")), work, checkout,
                               toolchains)
    verify_install_config(read("opencv_core_install.gpr"), checkout)
    verify_linkage(read("linkage.txt"), checkout, opencv_version)
    verify_run(read("run.log"), opencv_version)
    require(not mentions(read("build.log"), checkout),
            "build log references the development checkout")
    metadata = verify_environment(parse_environment(read("environment.txt")),
                                  checkout, alire)
    return {"solution": solution, "projects": projects,
            "metadata_referencing_checkout": metadata}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--evidence", required=True, type=Path)
    parser.add_argument("--checkout", required=True)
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

