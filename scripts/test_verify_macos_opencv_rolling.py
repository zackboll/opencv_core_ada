"""Exercise the rolling macOS verifier with tool-output fixtures and real symlinks."""

from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import verify_macos_opencv_rolling as rolling


class RollingVerifierTests(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.prefix = Path(scratch.name).resolve()
        self.versions = {"opencv": ["5.1.0_5"], "tbb": ["2023.2.0"],
                         "hwloc": ["2.16.0"], "openblas": ["0.3.34"]}
        self.pinned = []
        self.kegs = {}
        for name, (version,) in self.versions.items():
            keg = self.prefix / "Cellar" / name / version
            (keg / "lib").mkdir(parents=True)
            (self.prefix / "opt").mkdir(exist_ok=True)
            (self.prefix / "opt" / name).symlink_to(keg)
            self.kegs[name] = keg
        lib = self.kegs["opencv"] / "lib"
        (lib / "pkgconfig").mkdir()
        (lib / "pkgconfig" / "opencv5.pc").touch()
        (lib / "libopencv_core.5.1.0.dylib").touch()
        (lib / "libopencv_core.501.dylib").symlink_to("libopencv_core.5.1.0.dylib")
        (lib / "libopencv_core.dylib").symlink_to("libopencv_core.501.dylib")
        (self.kegs["tbb"] / "lib" / "libtbb.12.dylib").touch()
        self.core_name = str(self.prefix / "opt/opencv/lib/libopencv_core.501.dylib")
        self.tbb_name = str(self.prefix / "opt/tbb/lib/libtbb.12.dylib")
        self.pc_version = "5.1.0"
        self.libdir = self.prefix / "opt/opencv/lib"
        self.shim_dir = self.prefix / "build"
        self.shim_dir.mkdir()
        (self.shim_dir / "libopencv_core_shim.dylib").touch()
        self.shim_links = ["@rpath/libopencv_core_shim.dylib", self.core_name,
                           "/usr/lib/libc++.1.dylib"]

    def tool(self, *args):
        if args == ("brew", "--prefix"):
            return str(self.prefix)
        if args == ("brew", "list", "--formula", "--versions"):
            return "\n".join(f"{n} {' '.join(v)}" for n, v in self.versions.items())
        if args == ("brew", "list", "--formula", "--pinned"):
            return "\n".join(self.pinned)
        if args == ("pkg-config", "--modversion", "opencv5"):
            return self.pc_version
        if args == ("pkg-config", "--variable=pcfiledir", "opencv5"):
            return str(self.prefix / "opt/opencv/lib/pkgconfig")
        if args == ("pkg-config", "--variable=libdir", "opencv5"):
            return str(self.libdir)
        if args[0] == "otool":
            target = Path(args[2])
            if target.name.startswith("libopencv_core_shim"):
                names = [str(target)] + self.shim_links
            else:
                names = [str(target), self.core_name, self.tbb_name]
            return "\n".join(f"\t{n} (compatibility version 1.0.0, current version 1.0.0)"
                             for n in names)
        raise AssertionError(f"unexpected command {args}")

    def run_verify(self, shim=True):
        with patch.object(rolling, "output", side_effect=self.tool):
            rolling.verify(self.prefix, (5, 1), self.shim_dir if shim else None)

    def assert_rejected(self, fragment, shim=True):
        with self.assertRaises(ValueError) as caught:
            self.run_verify(shim)
        self.assertIn(fragment, str(caught.exception))

    def test_current_installation_passes(self):
        self.run_verify()

    def test_historical_opencv_rejected(self):
        # A consistent, fully linked historical keg (the PR #106 baseline).
        historical = self.prefix / "Cellar/opencv/5.0.0_12"
        historical.mkdir(parents=True)
        (self.prefix / "opt/opencv").unlink()
        (self.prefix / "opt/opencv").symlink_to(historical)
        self.versions["opencv"] = ["5.0.0_12"]
        self.assert_rejected("older than 5.1")

    def test_pinned_opencv_rejected(self):
        self.pinned = ["opencv"]
        self.assert_rejected("must not pin opencv")

    def test_competing_kegs_rejected(self):
        self.versions["opencv"] = ["5.0.0_12", "5.1.0_5"]
        self.assert_rejected("expected one installed version")

    def test_pkg_config_mismatch_rejected(self):
        self.pc_version = "5.0.0"
        self.assert_rejected("does not match formula")

    def test_foreign_libdir_rejected(self):
        foreign = self.prefix / "elsewhere"
        foreign.mkdir()
        self.libdir = foreign
        self.assert_rejected("is not inside")

    def test_shim_linking_other_opencv_rejected(self):
        self.shim_links[1] = "/usr/local/lib/libopencv_core.500.dylib"
        self.assert_rejected("expected exactly")

    def test_shim_libstdcxx_rejected(self):
        self.shim_links.append("/usr/lib/libstdc++.6.dylib")
        self.assert_rejected("unexpected libstdc++")

    def test_missing_shim_rejected(self):
        (self.shim_dir / "libopencv_core_shim.dylib").unlink()
        self.assert_rejected("missing production shim")


if __name__ == "__main__":
    unittest.main()
