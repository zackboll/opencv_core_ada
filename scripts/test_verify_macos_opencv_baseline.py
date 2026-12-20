"""Exercise the macOS CI verifier using tool output fixtures and real symlinks."""

from contextlib import redirect_stderr, redirect_stdout
import io
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import verify_macos_opencv_baseline as baseline


class BaselineVerifierTests(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.prefix = Path(scratch.name).resolve()
        self.opt = self.prefix / "opt"
        self.opt.mkdir()
        self.versions = {"hwloc": "2.15.0", "tbb": "2023.1.0", "openblas": "0.3.34", "opencv": "5.0.0_12"}
        self.pins = self.versions.copy()
        self.kegs = {}
        for name, version in self.versions.items():
            keg = self.prefix / "Cellar" / name / version
            (keg / "lib").mkdir(parents=True)
            (self.opt / name).symlink_to(keg)
            self.kegs[name] = keg
        self.pc = self.kegs["opencv"] / "lib/pkgconfig/opencv5.pc"
        self.pc.parent.mkdir()
        self.pc.touch()
        self.pc_dir = self.opt / "opencv/lib/pkgconfig"
        self.pc_version = "5.0.0"
        self.links = {}
        self.core = self.dylib("opencv", "libopencv_core.500.dylib", "libopencv_core.5.0.0.dylib")
        tbb = self.dylib("tbb", "libtbb.12.dylib", "libtbb.12.19.dylib")
        binding = self.dylib("tbb", "libtbbbind_2_5.3.dylib", "libtbbbind_2_5.3.19.dylib")
        allocator = self.dylib("tbb", "libtbbmalloc.2.dylib", "libtbbmalloc.2.19.dylib")
        hwloc = self.dylib("hwloc", "libhwloc.15.dylib", "libhwloc.15.dylib")
        blas = self.dylib("openblas", "libopenblas.0.dylib", "libopenblasp-r0.3.34.dylib")
        for name, alias, target in (("opencv", "libopencv_core.dylib", self.core),
                                    ("tbb", "libtbbmalloc.dylib", allocator),
                                    ("tbb", "libtbbbind_2_5.dylib", binding)):
            (self.kegs[name] / "lib" / alias).symlink_to(target.name)
        self.links[self.core] = [self.core, tbb, blas]
        self.links[binding] = [binding, hwloc]
        for relative in ("gcc/lib/gcc/current/libgfortran.5.dylib",
                         "gcc/lib/gcc/current/libquadmath.0.dylib", "libomp/lib/libomp.dylib"):
            name, rest = relative.split("/", 1)
            keg = self.prefix / "Cellar" / name / "fixture"
            (keg / rest).parent.mkdir(parents=True, exist_ok=True)
            (keg / rest).touch()
            if not (self.opt / name).exists():
                (self.opt / name).symlink_to(keg)
            self.links[blas].append(self.opt / relative)
        self.shim_dir = self.prefix / "build"
        self.shim_dir.mkdir()
        self.shim = self.shim_dir / "libopencv_core_shim.dylib"
        self.shim.touch()
        self.links[self.shim] = ["@rpath/libopencv_core_shim.dylib", self.core, "/usr/lib/libc++.1.dylib"]
        self.dylib_versions = {self.core: "5.0.0", tbb: "12.19.0", binding: "3.19.0",
                               allocator: "2.19.0", hwloc: "26.4.0"}

    def dylib(self, formula, alias, filename):
        lib = self.kegs[formula] / "lib"
        (lib / filename).touch()
        if alias != filename:
            (lib / alias).symlink_to(filename)
        path = self.opt / formula / "lib" / alias
        self.links[path] = [path, "/usr/lib/libSystem.B.dylib"]
        return path

    def tool(self, *args):
        if args == ("brew", "--prefix"):
            return str(self.prefix)
        if args == ("brew", "list", "--formula", "--versions"):
            return "\n".join(f"{name} {versions}" for name, versions in self.versions.items())
        if args == ("brew", "list", "--formula", "--pinned", "--versions"):
            return "\n".join(f"{name} {version}" for name, version in self.pins.items())
        if args == ("pkg-config", "--modversion", "opencv5"):
            return self.pc_version
        if args[:1] == ("pkg-config",) and args[-1] == "opencv5":
            opencv = self.opt / "opencv"
            return str({"--variable=prefix": opencv, "--variable=libdir": opencv / "lib",
                        "--variable=includedir": opencv / "include/opencv5",
                        "--variable=pcfiledir": self.pc_dir}[args[1]])
        if args[:2] == ("otool", "-L"):
            return f"{args[2]}:\n" + "\n".join(
                f"\t{link} (compatibility version 0.0.0, current version {self.dylib_versions.get(link, '0.0.0')})"
                for link in self.links[Path(args[2])]
            )
        raise AssertionError(f"unexpected command: {args}")

    def check(self, error=None):
        stdout, stderr = io.StringIO(), io.StringIO()
        args = ["verify", "--shim-dir", str(self.shim_dir)]
        with (patch.object(baseline, "PREFIX", self.prefix), patch.object(baseline, "output", self.tool),
              patch("sys.argv", args), redirect_stdout(stdout), redirect_stderr(stderr)):
            result = baseline.main()
        if error is None:
            self.assertEqual(result, 0, stderr.getvalue())
            self.assertIn("PASS macOS OpenCV baseline verification", stdout.getvalue())
        else:
            self.assertNotEqual(result, 0)
            self.assertIn(error, stderr.getvalue())
            self.assertNotIn("PASS macOS OpenCV baseline verification", stdout.getvalue())

    def test_exact_baseline(self):
        self.check()

    def test_missing_formula(self):
        del self.versions["hwloc"]
        self.check("hwloc: expected only 2.15.0, installed: []")

    def test_wrong_installed_version(self):
        self.versions["hwloc"] = "2.16.0"
        self.check("hwloc: expected only 2.15.0, installed: [['2.16.0']]")

    def test_multiple_installed_versions(self):
        self.versions["hwloc"] = "2.16.0 2.15.0"
        self.check("hwloc: expected only 2.15.0, installed: [['2.16.0', '2.15.0']]")

    def test_unreported_competing_cellar_keg(self):
        (self.kegs["hwloc"].parent / "2.16.0").mkdir()
        self.check("hwloc: unexpected competing Cellar kegs")

    def test_wrong_active_keg(self):
        other_keg = self.prefix / "wrong-keg" / "2.16.0"
        other_keg.mkdir(parents=True)
        (self.opt / "hwloc").unlink()
        (self.opt / "hwloc").symlink_to(other_keg)
        self.check(f"hwloc: active keg {other_keg}")

    def test_drift_after_success(self):
        self.check()
        new_keg = self.kegs["hwloc"].parent / "2.16.0"
        new_keg.mkdir()
        (self.opt / "hwloc").unlink()
        (self.opt / "hwloc").symlink_to(new_keg)
        self.versions["hwloc"] = "2.16.0 2.15.0"
        self.check("hwloc: expected only 2.15.0")

    def test_wrong_pin(self):
        self.pins["hwloc"] = "2.16.0"
        self.check("hwloc: missing exact Homebrew pin 2.15.0")

    def test_wrong_pkg_config_file_even_with_correct_version(self):
        self.pc_dir = self.prefix / "foreign-pkgconfig"
        self.pc_dir.mkdir()
        (self.pc_dir / "opencv5.pc").touch()
        self.check("opencv5: unexpected pkg-config file")

    def test_wrong_pkg_config_version(self):
        self.pc_version = "5.1.0"
        self.check("opencv5: expected 5.0.0, got 5.1.0")

    def test_wrong_library_target_in_exact_keg(self):
        self.core.unlink()
        wrong_target = self.kegs["opencv"] / "lib/libopencv_core.5.1.0.dylib"
        wrong_target.touch()
        self.core.symlink_to(wrong_target)
        self.check("libopencv_core.500.dylib: expected physical file")

    def test_wrong_mach_o_version_at_exact_path(self):
        self.dylib_versions[self.core] = "5.1.0"
        self.check("libopencv_core.500.dylib: expected Mach-O ID")

    def test_wrong_hwloc_dependency_link(self):
        binding = self.opt / "tbb/lib/libtbbbind_2_5.3.dylib"
        self.links[binding][1] = self.prefix / "Cellar/hwloc/2.16.0/lib/libhwloc.15.dylib"
        self.check("libtbbbind_2_5.3.dylib: expected")

    def test_unexpected_additional_link_in_production_shim(self):
        self.links[self.shim].append("@rpath/libopencv_core.501.dylib")
        self.check("libopencv_core_shim.dylib: non-system links")
