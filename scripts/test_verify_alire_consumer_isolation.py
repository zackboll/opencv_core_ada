"""Negative and positive controls for verify_alire_consumer_isolation.py."""

import json
from pathlib import Path
import tempfile
import unittest

import verify_alire_consumer_isolation as iso

CHECKOUT = "/Users/runner/work/opencv_core_ada/opencv_core_ada"
WORK = "/private/var/folders/td/T/core-alire-consumer.AbCd1234"
TOOLCHAIN = "/Users/runner/.local/share/alire/toolchains/gnat_native_16.1.0_x"

SOLUTION = f"""core_consumer=0.1.0-dev:
Origin: path {WORK}/core_consumer
Dependencies (direct):
   opencv_core~0.5.2
Pins (direct):
   opencv_core = {{ path='../opencv_core' }}
Dependencies (solution):
   opencv=5.1.0+_5
   opencv_core=0.5.2 (pinned)
   pkg_config=3.0.11
Dependencies (graph):
   core_consumer=0.1.0-dev --> opencv_core=0.5.2 (~0.5.2)
"""


def project(name, path, library_dir=None):
    directory = str(Path(path).parent) + "/"
    attributes = [{"kind": "list", "name": "Source_Dirs", "values": ["src/"]},
                  {"kind": "single", "name": "Project_Dir", "value": directory}]
    if library_dir:
        attributes.append({"kind": "single", "name": "Library_Dir", "value": library_dir})
    return {"project": {"name": name, "file-name": path, "directory": directory},
            "attributes": attributes}


class IsolationTests(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.evidence = Path(scratch.name)
        self.inspect = {
            "projects": [
                project("Core_Consumer", f"{WORK}/core_consumer/core_consumer.gpr"),
                project("OpenCV_Core", f"{WORK}/opencv_core/opencv_core.gpr", "lib"),
                project("OpenCV_Core_Shim", f"{WORK}/opencv_core/opencv_core_shim.gpr",
                        "lib")],
            "tree": {"project-search-paths": [f"{WORK}/core_consumer/",
                                              f"{WORK}/opencv_core/",
                                              f"{TOOLCHAIN}/share/gpr/"],
                     "source-search-paths": [f"{TOOLCHAIN}/adainclude/",
                                             f"{WORK}/core_consumer/src"],
                     "object-search-paths": [f"{WORK}/core_consumer/obj/"]}}
        self.files = {
            "solution.txt": SOLUTION,
            "build.log": "Compile\n   [Ada]          core_consumer.adb\n",
            "opencv_core_install.gpr":
                'Include_Switch := "-I/opt/homebrew/opt/opencv/include/opencv5";\n'
                'Library_Search_Switch := "-L/opt/homebrew/opt/opencv/lib";\n',
            "linkage.txt":
                f"{WORK}/core_consumer/bin/core_consumer:\n"
                "\t/opt/homebrew/opt/opencv/lib/libopencv_core.501.dylib (compat 501)\n"
                f"\tpath {WORK}/opencv_core/lib (offset 12)\n"
                f"{WORK}/opencv_core/lib/libopencv_core_shim.dylib:\n"
                "\t/opt/homebrew/opt/opencv/lib/libopencv_core.501.dylib (compat 501)\n",
            "run.log": "OpenCV 5.1.0\nPASS core consumer\n",
            # Harmless runner metadata names the checkout; must not fail.
            "environment.txt":
                f"GITHUB_WORKSPACE={CHECKOUT}\nPWD={WORK}/core_consumer\n"
                f"OLDPWD={CHECKOUT}\n_={CHECKOUT}/alire_install/bin/alr\n"
                f"PATH={TOOLCHAIN}/bin:{WORK}/tools:/opt/homebrew/bin:/usr/bin\n"
                "PKG_CONFIG_PATH=/opt/homebrew/opt/opencv/lib/pkgconfig\n"}

    def run_verify(self, version="5.1.0"):
        for name, text in self.files.items():
            (self.evidence / name).write_text(text, encoding="utf-8")
        (self.evidence / "gprinspect.json").write_text(json.dumps(self.inspect),
                                                       encoding="utf-8")
        return iso.verify(self.evidence, CHECKOUT, WORK, version, None, (TOOLCHAIN,))

    def assert_rejected(self, fragment, version="5.1.0"):
        with self.assertRaises(iso.IsolationError) as caught:
            self.run_verify(version)
        self.assertIn(fragment, str(caught.exception))

    def test_isolated_consumer_with_runner_metadata_passes(self):
        result = self.run_verify()
        self.assertEqual(result["solution"]["opencv"], "5.1.0+_5")
        self.assertEqual(result["metadata_referencing_checkout"],
                         ["GITHUB_WORKSPACE", "OLDPWD", "_"])

    def test_metadata_prefix_sibling_is_not_the_checkout(self):
        self.files["environment.txt"] += f"PKG_CONFIG_LIBDIR={CHECKOUT}-other/lib\n"
        self.run_verify()

    def test_gpr_project_from_checkout_rejected(self):
        self.inspect["projects"][1] = project("OpenCV_Core",
                                              f"{CHECKOUT}/opencv_core.gpr", "lib")
        self.assert_rejected("GPR project OpenCV_Core resolved from")

    def test_gpr_project_search_path_into_checkout_rejected(self):
        self.inspect["tree"]["project-search-paths"].append(f"{CHECKOUT}/")
        self.assert_rejected("project-search-paths references the development checkout")

    def test_library_directory_in_checkout_rejected(self):
        self.inspect["projects"][2]["attributes"].append(
            {"kind": "single", "name": "Library_Dir", "value": f"{CHECKOUT}/lib"})
        self.assert_rejected("Library_Dir references the development checkout")

    def test_include_directory_in_checkout_rejected(self):
        self.files["opencv_core_install.gpr"] = (
            f'Include_Switch := "-I{CHECKOUT}/include";\n'
            'Library_Search_Switch := "-L/opt/homebrew/opt/opencv/lib";\n')
        self.assert_rejected("Include_Switch references the development checkout")

    def test_include_search_variable_in_checkout_rejected(self):
        self.files["environment.txt"] += f"CPATH={CHECKOUT}/cpp\n"
        self.assert_rejected("environment CPATH references the development checkout")

    def test_production_shim_from_checkout_rejected(self):
        self.files["linkage.txt"] += (
            f"\t{CHECKOUT}/lib/libopencv_core_shim.dylib (compat 1)\n")
        self.assert_rejected("runtime loader dependency on the development checkout")

    def test_shim_source_dirs_in_checkout_rejected(self):
        self.inspect["projects"][2]["attributes"].append(
            {"kind": "list", "name": "Source_Dirs", "values": [f"{CHECKOUT}/cpp/"]})
        self.assert_rejected("Source_Dirs references the development checkout")

    def test_runtime_loader_rpath_into_checkout_rejected(self):
        self.files["linkage.txt"] += f"\tpath {CHECKOUT}/lib (offset 12)\n"
        self.assert_rejected("runtime loader dependency on the development checkout")

    def test_loader_environment_into_checkout_rejected(self):
        self.files["environment.txt"] += f"DYLD_LIBRARY_PATH={CHECKOUT}/lib\n"
        self.assert_rejected("DYLD_LIBRARY_PATH references the development checkout")

    def test_tool_path_into_checkout_rejected(self):
        self.files["environment.txt"] = self.files["environment.txt"].replace(
            "PATH=", f"PATH={CHECKOUT}/alire_install/bin:", 1)
        self.assert_rejected("PATH resolves tools from the development checkout")

    def test_incorrect_opencv_runtime_version_rejected(self):
        self.files["run.log"] = "OpenCV 5.0.0\nPASS core consumer\n"
        self.assert_rejected("ran against OpenCV 5.0.0, expected 5.1.0")

    def test_incorrect_opencv_linkage_rejected(self):
        self.files["linkage.txt"] = self.files["linkage.txt"].replace(
            "libopencv_core.501.dylib", "libopencv_core.500.dylib", 1)
        self.assert_rejected("links OpenCV Core 500, expected 5.1.0")

    def test_missing_dependency_solution_rejected(self):
        self.files["solution.txt"] = SOLUTION.replace(
            "Dependencies (graph):", "Dependencies (missing):\n   opencv*\n"
            "Dependencies (graph):")
        self.assert_rejected("incomplete Alire dependency solution")

    def test_unresolved_opencv_rejected(self):
        self.files["solution.txt"] = SOLUTION.replace("   opencv=5.1.0+_5\n", "")
        self.assert_rejected("opencv system dependency is not resolved")

    def test_unpinned_candidate_rejected(self):
        self.files["solution.txt"] = SOLUTION.replace(" (pinned)", "")
        self.assert_rejected("not resolved as a pinned dependency")

    def test_pin_to_checkout_rejected(self):
        self.files["solution.txt"] = SOLUTION.replace("'../opencv_core'", f"'{CHECKOUT}'")
        self.assert_rejected("not the exported snapshot")

    def test_missing_solution_section_rejected(self):
        self.files["solution.txt"] = "error: could not solve\n"
        self.assert_rejected("Alire solution section missing")

    def test_consumer_failure_rejected(self):
        self.files["run.log"] = "OpenCV 5.1.0\n"
        self.assert_rejected("consumer did not report PASS")


if __name__ == "__main__":
    unittest.main()

