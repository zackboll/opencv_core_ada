"""Negative and positive controls for verify_alire_consumer_isolation.py.

Every control builds real directories and runs the production verifier
against the live filesystem; nothing is mocked. R2 filesystem identity
controls need a genuinely case-insensitive and a genuinely case-sensitive
volume. The system temporary directory is probed first; otherwise
CORE_CASE_INSENSITIVE_DIR / CORE_CASE_SENSITIVE_DIR name a directory on such
a volume. A control whose volume is unavailable is skipped, unless its kind
is listed in CORE_REQUIRE_FILESYSTEM_CONTROLS (comma-separated:
case-insensitive, case-sensitive, symlink), in which case it fails.
"""

import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

import verify_alire_consumer_isolation as iso

SCRIPT = Path(__file__).resolve().with_name("verify_alire_consumer_isolation.py")
HOSTED = (Path(__file__).resolve().parent.parent / "docs" / "compat-510-evidence"
          / "hosted-run-50682535330-alire-consumer")
REQUIRED = {kind for kind in os.environ.get("CORE_REQUIRE_FILESYSTEM_CONTROLS", "")
            .split(",") if kind}


def identity(path):
    status = os.stat(path)
    return status.st_dev, status.st_ino


def probe(directory):
    """'case-insensitive', 'case-sensitive' or None for DIRECTORY's volume."""
    try:
        scratch = tempfile.mkdtemp(prefix="r2-probe-", dir=directory)
    except OSError:
        return None
    try:
        upper = os.path.join(scratch, "CaseProbe")
        lower = os.path.join(scratch, "caseprobe")
        os.mkdir(upper)
        if not os.path.lexists(lower):
            return "case-sensitive"
        return "case-insensitive" if identity(upper) == identity(lower) else None
    finally:
        shutil.rmtree(scratch, ignore_errors=True)


def symlinks_supported(directory):
    try:
        scratch = tempfile.mkdtemp(prefix="r2-link-", dir=directory)
    except OSError:
        return False
    try:
        os.symlink(".", os.path.join(scratch, "link"))
        return True
    except OSError:
        return False
    finally:
        shutil.rmtree(scratch, ignore_errors=True)


def volume(kind):
    variable = "CORE_" + kind.upper().replace("-", "_") + "_DIR"
    for candidate in (os.environ.get(variable), tempfile.gettempdir()):
        if candidate and os.path.isdir(candidate) and probe(candidate) == kind:
            return candidate
    return None


def need(test, kind):
    """A directory on a volume of KIND, or skip (fail when required)."""
    if kind == "symlink":
        directory = next((d for d in (volume("case-sensitive"), tempfile.gettempdir())
                          if d and symlinks_supported(d)), None)
    else:
        directory = volume(kind)
    if directory is None:
        message = f"no {kind} filesystem is available"
        if kind in REQUIRED:
            test.fail(message + " but CORE_REQUIRE_FILESYSTEM_CONTROLS requires it")
        test.skipTest(message)
    return directory


def make_dirs(*paths):
    for path in paths:
        os.makedirs(path, exist_ok=True)


def make_file(path, text="", executable=False):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as stream:
        stream.write(text)
    if executable:
        os.chmod(path, 0o755)


def project(name, path, **attributes):
    directory = os.path.dirname(path) + "/"
    records = [{"kind": "single", "name": "Project_Dir", "value": directory}]
    for attribute, value in attributes.items():
        if isinstance(value, list):
            records.append({"kind": "list", "name": attribute, "values": value})
        else:
            records.append({"kind": "single", "name": attribute, "value": value})
    return {"project": {"name": name, "file-name": path, "directory": directory},
            "attributes": records}


class Layout:
    """A real consumer, checkout and toolchain tree below BASE.

    HOME is BASE/<home>/runner. SPELL rewrites toolchain paths as GPRinspect
    reports them (identity by default); toolchain roots passed to the
    verifier keep the true spelling, as qualify_alire_consumer.sh derives
    them from `command -v`.
    """

    def __init__(self, base, home="home", triplet="x86_64-pc-linux-gnu",
                 target="x86_64-linux", flavor="elf", spell=None):
        base = os.path.realpath(base)
        self.base = base
        self.home = os.path.join(base, home, "runner")
        self.checkout = os.path.join(self.home, "work", "opencv_core_ada", "opencv_core_ada")
        self.toolchains = os.path.join(self.home, ".local", "share", "alire", "toolchains")
        self.gnat = os.path.join(self.toolchains, "gnat_native_16.1.0_9f74f58a")
        self.gprbuild = os.path.join(self.toolchains, "gprbuild_26.0.1_6bf7d80c")
        self.work = os.path.join(base, "tmp", "core-alire-consumer.AbCd1234")
        self.consumer = os.path.join(self.work, "core_consumer")
        self.snapshot = os.path.join(self.work, "opencv_core")
        self.alr = os.path.join(self.work, "tools", "alr")
        self.evidence = os.path.join(base, "evidence")
        self.spell = spell or (lambda path: path)
        self.version = "5.1.0"
        self.adalib = os.path.join(self.gnat, "lib", "gcc", triplet, "16.1.0")
        make_dirs(os.path.join(self.checkout, "lib"), os.path.join(self.checkout, "cpp"),
                  os.path.join(self.adalib, "adainclude"),
                  os.path.join(self.adalib, "adalib"), self.evidence)
        make_file(os.path.join(self.checkout, "opencv_core.gpr"))
        make_file(os.path.join(self.checkout, "alire_install", "bin", "alr"), executable=True)
        make_file(os.path.join(self.gnat, "bin", "gnat"), executable=True)
        make_file(os.path.join(self.gprbuild, "bin", "gprbuild"), executable=True)
        make_file(self.alr, executable=True)
        self.inspect = self.inspection(target)
        self.files = self.evidence_files(flavor)
        self.materialize()

    def inspection(self, target):
        gnat = self.spell(self.gnat)
        adalib = self.spell(self.adalib)
        consumer, snapshot = self.consumer, self.snapshot
        projects = [
            project("Core_Consumer", f"{consumer}/core_consumer.gpr",
                    Source_Dirs=["src/", "config/"], Object_Dir="obj/development",
                    Exec_Dir="bin"),
            project("Core_Consumer_Config", f"{consumer}/config/core_consumer_config.gpr",
                    Object_Dir=".", Exec_Dir="."),
            project("OpenCV_Core", f"{snapshot}/opencv_core.gpr",
                    Source_Dirs=["src/", "src/internal/", "config/"], Library_Dir="lib",
                    Library_Ali_Dir="lib", Object_Dir="obj/release",
                    Exec_Dir="obj/release"),
            project("OpenCV_Core_Shim", f"{snapshot}/opencv_core_shim.gpr",
                    Source_Dirs=["cpp/"], Library_Dir="lib", Library_Ali_Dir="lib",
                    Object_Dir="obj/shim/release", Exec_Dir="obj/shim/release"),
            project("Opencv_Core_Config", f"{snapshot}/config/opencv_core_config.gpr",
                    Object_Dir=".", Exec_Dir="."),
            project("OpenCV_Core_Install", f"{snapshot}/config/opencv_core_install.gpr",
                    Object_Dir=".", Exec_Dir=".")]
        # As on the hosted runner, the toolchain GPR directories do not exist.
        return {"projects": projects, "tree": {
            "project-search-paths": [
                f"{consumer}/", f"{snapshot}/", f"{gnat}/{target}/share/gpr/",
                f"{gnat}/{target}/lib/gnat/", f"{gnat}/share/gpr/", f"{gnat}/lib/gnat/"],
            "source-search-paths": [
                f"{consumer}/config", f"{consumer}/src", f"{snapshot}/config",
                f"{snapshot}/cpp", f"{snapshot}/src", f"{snapshot}/src/internal",
                f"{adalib}/adainclude/"],
            "object-search-paths": [
                f"{consumer}/obj/development/", f"{snapshot}/obj/release/",
                f"{snapshot}/obj/shim/release/", f"{adalib}/adalib/"]}}

    def evidence_files(self, flavor):
        gnat = self.spell(self.gnat)
        adalib = self.spell(self.adalib)
        consumer, snapshot = self.consumer, self.snapshot
        bin_path = f"{consumer}/bin/core_consumer"
        if flavor == "elf":
            shim = f"{snapshot}/lib/libopencv_core_shim.so"
            core = "/usr/local/lib/libopencv_core.so.501"
            linkage = (f"{bin_path}:\n"
                       f"\tlibopencv_core_shim.so => {shim} (0x0001)\n"
                       f"\tlibgnat-16.so => {gnat}/lib/libgnat-16.so (0x0002)\n"
                       f"\tlibopencv_core.so.501 => {core} (0x0003)\n"
                       " 0x000000000000001d (RUNPATH)            Library runpath: "
                       "[$ORIGIN/../../opencv_core/lib:$ORIGIN/../obj/development:"
                       f"{adalib}/adalib:{gnat}/lib]\n"
                       f"{shim}:\n"
                       f"\tlibopencv_core.so.501 => {core} (0x0003)\n")
        else:
            shim = f"{snapshot}/lib/libopencv_core_shim.dylib"
            core = "/opt/homebrew/opt/opencv/lib/libopencv_core.501.dylib"
            linkage = (f"{bin_path}:\n"
                       "\t@rpath/libopencv_core_shim.dylib (compatibility version 0.0.0)\n"
                       "         path @loader_path/../..//opencv_core/lib (offset 12)\n"
                       f"         path {adalib}/adalib (offset 12)\n"
                       f"         path {self.gnat}/lib (offset 12)\n"
                       f"{shim}:\n"
                       f"\t{core} (compatibility version 501.0.0)\n")
        path = ":".join((f"{self.gprbuild}/bin", f"{self.gnat}/bin",
                         os.path.dirname(self.alr), "/usr/bin", "/bin"))
        return {
            "solution.txt":
                f"core_consumer=0.1.0-dev:\nOrigin: path {consumer}\n"
                "Dependencies (direct):\n   opencv_core~0.5.2\n"
                "Pins (direct):\n   opencv_core = { path='../opencv_core' }\n"
                "Dependencies (solution):\n   opencv=5.1.0+_5\n"
                "   opencv_core=0.5.2 (pinned)\n   pkg_config=3.0.11\n"
                "Dependencies (graph):\n"
                "   core_consumer=0.1.0-dev --> opencv_core=0.5.2 (~0.5.2)\n",
            "build.log":
                "Compile\n   [Ada]          core_consumer.adb\n"
                f"g++ -c -I{snapshot}/cpp -I/usr/local/include/opencv5 "
                f"{snapshot}/cpp/opencv_core_shim.cpp\n"
                f"gnatlink -L{adalib}/adalib/ -Wl,-rpath,{gnat}/lib -o {bin_path}\n",
            "opencv_core_install.gpr":
                'Include_Switch := "-I/usr/local/include/opencv5";\n'
                'Library_Search_Switch := "-L/usr/local/lib";\n',
            "linkage.txt": linkage,
            "run.log": "OpenCV 5.1.0\nPASS core consumer\n",
            # Harmless runner metadata names the checkout; must not fail.
            "environment.txt":
                f"GITHUB_WORKSPACE={self.checkout}\nPWD={consumer}\n"
                f"OLDPWD={self.checkout}\n_={self.checkout}/alire_install/bin/alr\n"
                f"HOME={self.home}\nPATH={path}\n"
                "PKG_CONFIG_PATH=/usr/local/lib/pkgconfig\n"
                f"GPR_PROJECT_PATH={consumer}:{snapshot}\n"
                f"LD_LIBRARY_PATH={self.gnat}/lib\n"}

    def materialize(self):
        """Create every project file and path attribute the inspection names."""
        for item in self.inspect["projects"]:
            record = item["project"]
            if not os.path.lexists(record["file-name"]):
                make_file(record["file-name"])
            for attribute in item["attributes"]:
                if attribute["name"] in iso.PATH_ATTRIBUTES:
                    for value in attribute.get("values") or [attribute["value"]]:
                        target = os.path.join(record["directory"], value)
                        if not os.path.lexists(target):
                            make_dirs(target)

    @property
    def toolchain_roots(self):
        return (self.gnat, self.gprbuild)

    def write(self):
        for name, text in self.files.items():
            make_file(os.path.join(self.evidence, name), text)
        make_file(os.path.join(self.evidence, "gprinspect.json"), json.dumps(self.inspect))

    def verify(self, checkouts=None, toolchains=None, alire=None):
        self.write()
        return iso.verify(self.evidence, checkouts or (self.checkout,), self.work,
                          self.version, alire or self.alr,
                          self.toolchain_roots if toolchains is None else toolchains)

    def add_search_path(self, path, key="project-search-paths"):
        self.inspect["tree"][key].append(path)

    def add_attribute(self, index, name, values):
        kind = "list" if isinstance(values, list) else "single"
        field = "values" if kind == "list" else "value"
        self.inspect["projects"][index]["attributes"].append(
            {"kind": kind, "name": name, field: values})


def replay_hosted(base):
    """Rebuild the hosted run 50682535330 consumer below BASE.

    The retained evidence is copied byte-for-byte except that the runner
    prefixes /Users/runner, /users/runner and /private/var/folders are
    relocated below BASE, preserving their exact spelling. Only directories a
    real installation has are created, under the /Users spelling.
    """
    base = os.path.realpath(base)
    evidence = os.path.join(base, "evidence")
    os.makedirs(evidence)
    prefixes = re.compile(r"/Users/runner|/users/runner|/private/var/folders")
    for source in sorted(HOSTED.iterdir()):
        text = source.read_text(encoding="utf-8")
        make_file(os.path.join(evidence, source.name),
                  prefixes.sub(lambda match: base + match.group(0), text))
    inspect = json.loads(Path(evidence, "gprinspect.json").read_text(encoding="utf-8"))
    home = os.path.join(base, "Users", "runner")
    toolchains = os.path.join(home, ".local", "share", "alire", "toolchains")
    gnat = os.path.join(toolchains, "gnat_native_16.1.0_657cf254")
    gprbuild = os.path.join(toolchains, "gprbuild_26.0.1_6bf7d80c")
    adalib = os.path.join(gnat, "lib", "gcc", "aarch64-apple-darwin24.6.0", "16.1.0")
    work = os.path.join(base, "private", "var", "folders", "td",
                        "609dj45d7gl546wl1mn7dsbh0000gn", "T",
                        "core-alire-consumer.loJLRsoN")
    checkout = os.path.join(home, "work", "opencv_core_ada", "opencv_core_ada")
    make_dirs(checkout, os.path.join(adalib, "adainclude"), os.path.join(adalib, "adalib"))
    make_file(os.path.join(gnat, "bin", "gnat"), executable=True)
    make_file(os.path.join(gprbuild, "bin", "gprbuild"), executable=True)
    make_file(os.path.join(work, "tools", "alr"), executable=True)
    for item in inspect["projects"]:
        record = item["project"]
        make_file(record["file-name"])
        for attribute in item["attributes"]:
            if attribute["name"] in iso.PATH_ATTRIBUTES:
                for value in attribute.get("values") or [attribute["value"]]:
                    make_dirs(os.path.join(record["directory"], value))
    return {"evidence": evidence, "checkout": checkout, "work": work,
            "alire": os.path.join(work, "tools", "alr"), "toolchains": (gnat, gprbuild)}


class Scratch(unittest.TestCase):
    def scratch(self, directory=None):
        path = tempfile.mkdtemp(prefix="r2-iso-", dir=directory)
        self.addCleanup(shutil.rmtree, path, True)
        return path

    def layout(self, directory=None, **options):
        return Layout(self.scratch(directory), **options)

    def assert_rejected(self, layout, fragment, **options):
        with self.assertRaises(iso.IsolationError) as caught:
            layout.verify(**options)
        self.assertIn(fragment, str(caught.exception))
        return str(caught.exception)



class IsolationTests(Scratch):
    """R1 controls, now evaluated against real directories."""

    def setUp(self):
        self.tree = self.layout()

    def test_isolated_consumer_with_runner_metadata_passes(self):
        result = self.tree.verify()
        self.assertEqual(result["solution"]["opencv"], "5.1.0+_5")
        self.assertEqual(result["metadata_referencing_checkout"],
                         ["GITHUB_WORKSPACE", "OLDPWD", "_"])
        self.assertEqual(result["toolchains"], sorted(self.tree.toolchain_roots))

    def test_metadata_prefix_sibling_is_not_the_checkout(self):
        make_dirs(f"{self.tree.checkout}-other/lib")
        self.tree.files["environment.txt"] += (
            f"PKG_CONFIG_LIBDIR={self.tree.checkout}-other/lib\n")
        self.tree.verify()

    def test_gpr_project_from_checkout_rejected(self):
        self.tree.inspect["projects"][2] = project(
            "OpenCV_Core", f"{self.tree.checkout}/opencv_core.gpr")
        self.assert_rejected(self.tree, "GPR project OpenCV_Core file-name references "
                                        "the development checkout")

    def test_gpr_project_search_path_into_checkout_rejected(self):
        self.tree.add_search_path(f"{self.tree.checkout}/")
        self.assert_rejected(self.tree,
                             "project-search-paths references the development checkout")

    def test_library_directory_in_checkout_rejected(self):
        self.tree.add_attribute(3, "Library_Dir", f"{self.tree.checkout}/lib")
        self.assert_rejected(self.tree, "Library_Dir references the development checkout")

    def test_include_directory_in_checkout_rejected(self):
        self.tree.files["opencv_core_install.gpr"] = (
            f'Include_Switch := "-I{self.tree.checkout}/include";\n'
            'Library_Search_Switch := "-L/usr/local/lib";\n')
        self.assert_rejected(self.tree, "Include_Switch references the development checkout")

    def test_include_search_variable_in_checkout_rejected(self):
        self.tree.files["environment.txt"] += f"CPATH={self.tree.checkout}/cpp\n"
        self.assert_rejected(self.tree,
                             "environment CPATH references the development checkout")

    def test_production_shim_from_checkout_rejected(self):
        self.tree.files["linkage.txt"] += (
            f"\tlibopencv_core_shim.so => {self.tree.checkout}/lib/libopencv_core_shim.so\n")
        self.assert_rejected(self.tree, "runtime loader dependency")

    def test_shim_source_dirs_in_checkout_rejected(self):
        self.tree.add_attribute(3, "Source_Dirs", [f"{self.tree.checkout}/cpp/"])
        self.assert_rejected(self.tree, "Source_Dirs references the development checkout")

    def test_runtime_loader_rpath_into_checkout_rejected(self):
        self.tree.files["linkage.txt"] += (
            f" 0x1d (RUNPATH) Library runpath: [{self.tree.checkout}/lib]\n")
        self.assert_rejected(self.tree, "references the development checkout")

    def test_loader_environment_into_checkout_rejected(self):
        self.tree.files["environment.txt"] += f"DYLD_LIBRARY_PATH={self.tree.checkout}/lib\n"
        self.assert_rejected(self.tree,
                             "DYLD_LIBRARY_PATH references the development checkout")

    def test_tool_path_into_checkout_rejected(self):
        self.tree.files["environment.txt"] = self.tree.files["environment.txt"].replace(
            "PATH=", f"PATH={self.tree.checkout}/alire_install/bin:", 1)
        self.assert_rejected(self.tree, "PATH resolves tools from the development checkout")

    def test_incorrect_opencv_runtime_version_rejected(self):
        self.tree.files["run.log"] = "OpenCV 5.0.0\nPASS core consumer\n"
        self.assert_rejected(self.tree, "ran against OpenCV 5.0.0, expected 5.1.0")

    def test_incorrect_opencv_linkage_rejected(self):
        self.tree.files["linkage.txt"] = self.tree.files["linkage.txt"].replace(
            "libopencv_core.so.501 => /usr/local/lib/libopencv_core.so.501",
            "libopencv_core.so.500 => /usr/local/lib/libopencv_core.so.500", 1)
        self.assert_rejected(self.tree, "links OpenCV Core 500, expected 5.1.0")

    def test_missing_opencv_linkage_rejected(self):
        self.tree.files["linkage.txt"] = re.sub(r".*libopencv_core\.so.*\n", "",
                                                self.tree.files["linkage.txt"])
        self.assert_rejected(self.tree, "consumer does not link OpenCV Core 5.1.0")

    def test_missing_dependency_solution_rejected(self):
        self.tree.files["solution.txt"] = self.tree.files["solution.txt"].replace(
            "Dependencies (graph):", "Dependencies (missing):\n   opencv*\n"
            "Dependencies (graph):")
        self.assert_rejected(self.tree, "incomplete Alire dependency solution")

    def test_unresolved_opencv_rejected(self):
        self.tree.files["solution.txt"] = self.tree.files["solution.txt"].replace(
            "   opencv=5.1.0+_5\n", "")
        self.assert_rejected(self.tree, "opencv system dependency is not resolved")

    def test_unpinned_candidate_rejected(self):
        self.tree.files["solution.txt"] = self.tree.files["solution.txt"].replace(
            " (pinned)", "")
        self.assert_rejected(self.tree, "not resolved as a pinned dependency")

    def test_pin_to_checkout_rejected(self):
        self.tree.files["solution.txt"] = self.tree.files["solution.txt"].replace(
            "'../opencv_core'", f"'{self.tree.checkout}'")
        self.assert_rejected(self.tree, "not the exported snapshot")

    def test_missing_solution_section_rejected(self):
        self.tree.files["solution.txt"] = "error: could not solve\n"
        self.assert_rejected(self.tree, "Alire solution section missing")

    def test_consumer_failure_rejected(self):
        self.tree.files["run.log"] = "OpenCV 5.1.0\n"
        self.assert_rejected(self.tree, "consumer did not report PASS")



class HostedMacosReplayTests(Scratch):
    """The exact retained hosted configuration of run 50682535330."""

    def replay(self, kind):
        return replay_hosted(self.scratch(need(self, kind)))

    @staticmethod
    def run_replay(case):
        return iso.verify(case["evidence"], (case["checkout"],), case["work"], "5.1.0",
                          case["alire"], case["toolchains"])

    def test_retained_evidence_is_the_original_failure(self):
        inspect = json.loads((HOSTED / "gprinspect.json").read_text(encoding="utf-8"))
        environment = (HOSTED / "environment.txt").read_text(encoding="utf-8")
        self.assertIn("/users/runner/.local/share/alire/toolchains/gnat_native_16.1.0_"
                      "657cf254/aarch64-darwin/share/gpr/",
                      inspect["tree"]["project-search-paths"])
        self.assertIn("PATH=/Users/runner/.local/share/alire/toolchains/gprbuild_26.0.1_"
                      "6bf7d80c/bin:/Users/runner/.local/share/alire/toolchains/"
                      "gnat_native_16.1.0_657cf254/bin:", environment)
        self.assertNotIn("/users/runner", environment)

    def test_hosted_configuration_accepted_on_case_insensitive_volume(self):
        case = self.replay("case-insensitive")
        gnat = case["toolchains"][0]
        lower = gnat.replace("/Users/runner/", "/users/runner/")
        self.assertNotEqual(gnat, lower)
        self.assertEqual(identity(gnat), identity(lower))
        result = self.run_replay(case)
        self.assertEqual(result["solution"]["opencv"], "5.1.0+_5")
        self.assertEqual(result["metadata_referencing_checkout"], ["GITHUB_WORKSPACE"])

    def test_hosted_configuration_rejected_on_case_sensitive_volume(self):
        case = self.replay("case-sensitive")
        with self.assertRaises(iso.IsolationError) as caught:
            self.run_replay(case)
        message = str(caught.exception)
        self.assertIn("GPR project-search-paths outside the consumer and toolchain: ", message)
        self.assertIn("/users/runner/.local/share/alire/toolchains/", message)

    def test_hosted_alternate_checkout_spelling_rejected(self):
        case = self.replay("case-insensitive")
        alternate = case["checkout"].replace("/Users/runner/", "/users/runner/")
        self.assertNotEqual(alternate, case["checkout"])
        with open(os.path.join(case["evidence"], "linkage.txt"), "a",
                  encoding="utf-8") as stream:
            stream.write(f"         path {alternate}/lib (offset 12)\n")
        with self.assertRaises(iso.IsolationError) as caught:
            self.run_replay(case)
        self.assertIn("references the development checkout", str(caught.exception))


def spell_users(path):
    return path.replace("/Users/", "/users/")


class CaseIdentityTests(Scratch):
    """Equivalent and distinct spellings on real volumes."""

    def test_case_equivalent_toolchain_spelling_accepted(self):
        tree = self.layout(need(self, "case-insensitive"), home="Users", spell=spell_users,
                           flavor="macho", triplet="aarch64-apple-darwin24.6.0",
                           target="aarch64-darwin")
        tree.verify()

    def test_case_equivalent_toolchain_root_argument_accepted(self):
        tree = self.layout(need(self, "case-insensitive"), home="Users")
        result = tree.verify(toolchains=tuple(spell_users(root)
                                              for root in tree.toolchain_roots))
        self.assertEqual(len(result["toolchains"]), 2)

    def test_alternate_spelling_of_checkout_rejected(self):
        tree = self.layout(need(self, "case-insensitive"), home="Users")
        tree.add_attribute(3, "Source_Dirs", [f"{spell_users(tree.checkout)}/cpp/"])
        self.assert_rejected(tree, "Source_Dirs references the development checkout")

    def test_alternate_spelling_of_checkout_in_environment_rejected(self):
        tree = self.layout(need(self, "case-insensitive"), home="Users")
        shouted = spell_users(tree.checkout).replace("opencv_core_ada", "OPENCV_CORE_ADA")
        tree.files["environment.txt"] += f"LIBRARY_PATH={shouted}/LIB\n"
        self.assert_rejected(tree, "LIBRARY_PATH references the development checkout")

    def test_case_distinct_directory_rejected_on_case_sensitive_volume(self):
        tree = self.layout(need(self, "case-sensitive"), home="Users")
        shadow = spell_users(tree.gnat)
        make_dirs(os.path.join(shadow, "share", "gpr"))
        make_file(os.path.join(shadow, "bin", "gnat"), executable=True)
        self.assertNotEqual(identity(shadow), identity(tree.gnat))
        tree.add_search_path(f"{shadow}/share/gpr/")
        self.assert_rejected(tree, "project-search-paths outside the consumer and toolchain")

    def test_case_spelled_toolchain_rejected_on_case_sensitive_volume(self):
        tree = self.layout(need(self, "case-sensitive"), home="Users", spell=spell_users)
        self.assert_rejected(tree, "outside the consumer and toolchain")

    def test_case_spelled_checkout_is_distinct_on_case_sensitive_volume(self):
        tree = self.layout(need(self, "case-sensitive"), home="Users")
        other = spell_users(tree.checkout)
        make_dirs(os.path.join(other, "lib"))
        tree.files["environment.txt"] += f"LIBRARY_PATH={other}/lib\n"
        tree.verify()



class SymlinkAndNormalizationTests(Scratch):
    def setUp(self):
        self.tree = self.layout(need(self, "symlink"))

    def test_symlink_into_toolchain_accepted(self):
        link = os.path.join(self.tree.base, "toolchain-link")
        os.symlink(self.tree.gnat, link)
        self.tree.add_search_path(f"{link}/share/gpr/")
        self.tree.add_search_path(f"{link}/lib/gcc/", "object-search-paths")
        self.tree.verify()

    def test_toolchain_root_given_through_symlink_accepted(self):
        link = os.path.join(self.tree.base, "gnat-current")
        os.symlink(self.tree.gnat, link)
        result = self.tree.verify(toolchains=(link, self.tree.gprbuild))
        self.assertIn(self.tree.gnat, result["toolchains"])

    def test_normalized_paths_inside_authorized_roots_accepted(self):
        gnat = self.tree.gnat
        self.tree.add_search_path(f"{gnat}/bin/../lib/./gcc//x86_64-pc-linux-gnu/16.1.0/"
                                  "adalib/", "object-search-paths")
        self.tree.add_search_path(f"{gnat}/bin/../share/gpr/")
        self.tree.add_attribute(3, "Object_Dir", "./obj/../obj/shim/release")
        self.tree.verify()

    def test_symlink_into_checkout_rejected(self):
        os.symlink(os.path.join(self.tree.checkout, "cpp"),
                   os.path.join(self.tree.snapshot, "vendor"))
        self.tree.add_attribute(3, "Source_Dirs", ["vendor/"])
        self.assert_rejected(self.tree, "Source_Dirs references the development checkout")

    def test_search_path_through_symlink_into_checkout_rejected(self):
        os.symlink(self.tree.checkout, os.path.join(self.tree.work, "upstream"))
        self.tree.add_search_path(f"{self.tree.work}/upstream/", "source-search-paths")
        self.assert_rejected(self.tree,
                             "source-search-paths references the development checkout")

    def test_linkage_symlink_into_checkout_rejected(self):
        os.symlink(os.path.join(self.tree.checkout, "lib"),
                   os.path.join(self.tree.base, "shimlib"))
        self.tree.files["linkage.txt"] += (
            f"\tlibopencv_core_shim.so => {self.tree.base}/shimlib/libopencv_core_shim.so\n")
        self.assert_rejected(self.tree, "references the development checkout")

    def test_relative_escape_from_authorized_root_rejected(self):
        make_dirs(os.path.join(self.tree.base, "outside", "share", "gpr"))
        escape = os.path.relpath(os.path.join(self.tree.base, "outside"), self.tree.gnat)
        self.assertTrue(escape.startswith(".."))
        self.tree.add_search_path(f"{self.tree.gnat}/{escape}/share/gpr/")
        self.assert_rejected(self.tree, "project-search-paths outside the consumer and "
                                        "toolchain")

    def test_relative_escape_into_checkout_rejected(self):
        relative = os.path.relpath(self.tree.checkout, self.tree.snapshot)
        self.tree.add_attribute(3, "Source_Dirs", [f"{relative}/cpp/"])
        self.assert_rejected(self.tree, "Source_Dirs references the development checkout")

    def test_origin_escape_into_checkout_rejected(self):
        relative = os.path.relpath(os.path.join(self.tree.checkout, "lib"),
                                   os.path.join(self.tree.consumer, "bin"))
        self.tree.files["linkage.txt"] = self.tree.files["linkage.txt"].replace(
            "Library runpath: [", f"Library runpath: [$ORIGIN/{relative}:", 1)
        self.assert_rejected(self.tree, "references the development checkout")

    def test_dot_segment_spelling_of_checkout_rejected(self):
        spelled = f"{self.tree.home}/work/./opencv_core_ada//opencv_core_ada/lib"
        self.assertNotIn(self.tree.checkout, spelled)
        self.tree.files["environment.txt"] += f"LD_PRELOAD={spelled}/libx.so\n"
        self.assert_rejected(self.tree, "LD_PRELOAD references the development checkout")

    def test_ambiguous_dotdot_after_missing_component_rejected(self):
        self.tree.add_search_path(f"{self.tree.gnat}/absent/../../gprbuild_26.0.1_6bf7d80c/")
        self.assert_rejected(self.tree, "ambiguous path")

    def test_dangling_symlink_attribute_rejected(self):
        os.symlink(os.path.join(self.tree.base, "gone"),
                   os.path.join(self.tree.snapshot, "dangling"))
        self.tree.add_attribute(3, "Source_Dirs", ["dangling/"])
        self.assert_rejected(self.tree, "path does not resolve")

    def test_snapshot_symlink_to_checkout_rejected(self):
        shutil.rmtree(self.tree.snapshot)
        os.symlink(self.tree.checkout, self.tree.snapshot)
        with self.assertRaises(iso.IsolationError) as caught:
            self.tree.verify()
        self.assertIn("development checkout", str(caught.exception))

    def test_checkout_given_through_symlink_still_prohibited(self):
        link = os.path.join(self.tree.base, "checkout-link")
        os.symlink(self.tree.checkout, link)
        self.tree.add_attribute(3, "Source_Dirs", [f"{self.tree.checkout}/cpp/"])
        self.assert_rejected(self.tree, "Source_Dirs references the development checkout",
                             checkouts=(link,))



class ContainmentTests(Scratch):
    def setUp(self):
        self.tree = self.layout()

    def test_linux_consumer_layout_accepted(self):
        result = self.tree.verify()
        self.assertEqual(result["projects"],
                         ["core_consumer", "core_consumer_config", "opencv_core",
                          "opencv_core_config", "opencv_core_install", "opencv_core_shim"])

    def test_similarly_named_sibling_of_toolchain_rejected(self):
        sibling = f"{self.tree.gnat}-shadow"
        make_dirs(f"{sibling}/share/gpr")
        self.assertTrue(sibling.startswith(self.tree.gnat))
        self.tree.add_search_path(f"{sibling}/share/gpr/")
        self.assert_rejected(self.tree, "project-search-paths outside the consumer and "
                                        "toolchain")

    def test_similarly_named_sibling_of_consumer_rejected(self):
        sibling = f"{self.tree.work}x/opencv_core"
        make_dirs(sibling)
        self.tree.add_search_path(f"{sibling}/", "source-search-paths")
        self.assert_rejected(self.tree, "source-search-paths outside the consumer and "
                                        "toolchain")

    def test_missing_search_path_outside_roots_rejected(self):
        self.tree.add_search_path(f"{self.tree.toolchains}/gnat_native_99/share/gpr/")
        self.assert_rejected(self.tree, "outside the consumer and toolchain")

    def test_missing_project_file_rejected(self):
        os.remove(os.path.join(self.tree.snapshot, "opencv_core_shim.gpr"))
        self.assert_rejected(self.tree, "GPR project OpenCV_Core_Shim file-name does not "
                                        "exist")

    def test_missing_attribute_directory_rejected(self):
        self.tree.add_attribute(3, "Library_Src_Dir", "include-missing")
        self.assert_rejected(self.tree, "Library_Src_Dir does not exist")

    def test_unresolved_relative_search_path_rejected(self):
        self.tree.add_search_path("share/gpr/")
        self.assert_rejected(self.tree, "is not an absolute path")

    def test_missing_search_section_rejected(self):
        del self.tree.inspect["tree"]["source-search-paths"]
        self.assert_rejected(self.tree, "gprinspect reported no source-search-paths")

    def test_missing_required_project_rejected(self):
        del self.tree.inspect["projects"][3]
        self.assert_rejected(self.tree, "resolved GPR tree lacks")

    def test_project_outside_consumer_rejected(self):
        elsewhere = os.path.join(self.tree.base, "elsewhere", "opencv_core.gpr")
        make_file(elsewhere)
        self.tree.inspect["projects"][2] = project("OpenCV_Core", elsewhere)
        self.assert_rejected(self.tree, "outside the consumer and toolchain")

    def test_missing_toolchain_root_rejected(self):
        self.assert_rejected(self.tree, "toolchain root does not exist",
                             toolchains=(f"{self.tree.gnat}-missing",))

    def test_no_toolchain_root_rejected(self):
        self.assert_rejected(self.tree, "no toolchain root was identified", toolchains=())

    def test_home_as_toolchain_root_rejected(self):
        make_file(os.path.join(self.tree.home, "bin", "gnat"), executable=True)
        self.assert_rejected(self.tree, "toolchain root contains",
                             toolchains=(self.tree.home,))

    def test_alire_installation_directory_rejected_as_toolchain_root(self):
        alire = os.path.dirname(self.tree.toolchains)
        for root in (alire, self.tree.toolchains):
            self.assert_rejected(self.tree, "provides no bin/gnat or bin/gprbuild",
                                 toolchains=(root,))

    def test_toolchain_off_consumer_path_rejected(self):
        other = os.path.join(self.tree.base, "opt", "gnat")
        make_file(os.path.join(other, "bin", "gnat"), executable=True)
        self.assert_rejected(self.tree, "bin directory is not on the consumer PATH",
                             toolchains=(other,))

    def test_toolchain_inside_checkout_rejected(self):
        self.assert_rejected(self.tree, "toolchain root is inside the development checkout",
                             toolchains=(os.path.join(self.tree.checkout, "alire_install"),))

    def test_second_prohibited_checkout_rejected(self):
        development = os.path.join(self.tree.base, "development")
        make_dirs(os.path.join(development, "lib"))
        self.tree.files["linkage.txt"] += f"\tlibx.so => {development}/lib/libx.so\n"
        self.tree.verify()
        self.assert_rejected(self.tree, "references the development checkout",
                             checkouts=(self.tree.checkout, development))

    def test_missing_checkout_rejected(self):
        self.assert_rejected(self.tree, "development checkout does not exist",
                             checkouts=(f"{self.tree.checkout}-missing",))

    def test_consumer_inside_checkout_rejected(self):
        self.assert_rejected(self.tree, "overlap", checkouts=(self.tree.base,))

    def test_build_log_reference_to_checkout_rejected(self):
        self.tree.files["build.log"] += f"g++ -I{self.tree.checkout}/cpp x.cpp\n"
        self.assert_rejected(self.tree, "build log references the development checkout")



class CommandLineTests(Scratch):
    """The production entry point used by qualify_alire_consumer.sh."""

    @staticmethod
    def invoke(tree, *extra):
        tree.write()
        arguments = [sys.executable, str(SCRIPT), "--evidence", tree.evidence,
                     "--checkout", tree.checkout, "--work", tree.work,
                     "--opencv-version", tree.version, "--alire", tree.alr]
        for root in tree.toolchain_roots:
            arguments += ["--toolchain", root]
        return subprocess.run(arguments + list(extra), capture_output=True, text=True,
                              check=False)

    def test_command_line_accepts_isolated_consumer(self):
        tree = self.layout()
        completed = self.invoke(tree)
        self.assertEqual(completed.returncode, 0, completed.stderr)
        self.assertIn("PASS Alire consumer isolation", completed.stdout)
        recorded = json.loads(Path(tree.evidence, "isolation.json").read_text(
            encoding="utf-8"))
        self.assertEqual(recorded["toolchains"], sorted(tree.toolchain_roots))

    def test_command_line_rejects_with_hosted_message(self):
        tree = self.layout()
        sibling = f"{tree.gnat}-shadow/share/gpr"
        make_dirs(sibling)
        tree.add_search_path(sibling + "/")
        completed = self.invoke(tree)
        self.assertEqual(completed.returncode, 1)
        self.assertIn("error: GPR project-search-paths outside the consumer and toolchain",
                      completed.stderr)
        self.assertFalse(os.path.exists(os.path.join(tree.evidence, "isolation.json")))

    def test_command_line_repeatable_checkout(self):
        tree = self.layout()
        development = os.path.join(tree.base, "development")
        make_dirs(development)
        tree.files["build.log"] += f"note {development}/src\n"
        completed = self.invoke(tree, "--checkout", development)
        self.assertEqual(completed.returncode, 1)
        self.assertIn("build log references the development checkout", completed.stderr)


if __name__ == "__main__":
    unittest.main()

