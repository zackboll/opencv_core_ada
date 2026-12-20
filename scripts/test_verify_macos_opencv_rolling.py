"""Exercise the rolling macOS verifier with tool-output fixtures and real symlinks."""

import json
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
        # Current catalog (stable, revision), as `brew info --json=v2` after
        # `brew update` reports it (hosted run 50656954513 values).
        self.catalog = {"opencv": ("5.1.0", 5), "tbb": ("2023.2.0", 0),
                        "hwloc": ("2.16.0", 0), "openblas": ("0.3.34", 0)}
        self.outdated = set()
        self.tap_head = "0123456789abcdef0123456789abcdef01234567"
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
        if args[:3] == ("brew", "info", "--json=v2"):
            return json.dumps({"formulae": [
                {"name": name, "tap": "homebrew/core", "tap_git_head": self.tap_head,
                 "versions": {"stable": stable, "head": "HEAD", "bottle": True},
                 "revision": revision,
                 "installed": [{"version": v} for v in self.versions.get(name, [])],
                 "linked_keg": None if name == "openblas" else
                 (self.versions[name][-1] if self.versions.get(name) else None),
                 "pinned": name in self.pinned, "outdated": name in self.outdated}
                for name, (stable, revision) in self.catalog.items()
                if name in args[3:]], "casks": []})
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

    def run_verify(self, shim=True, record=None, expect=None):
        with patch.object(rolling, "output", side_effect=self.tool):
            return rolling.verify(self.prefix, (5, 1), self.shim_dir if shim else None,
                                  record, expect)

    def install_keg(self, name, version):
        """Install VERSION as the sole active keg of NAME (real symlinks)."""
        keg = self.prefix / "Cellar" / name / version
        (keg / "lib").mkdir(parents=True, exist_ok=True)
        (self.prefix / "opt" / name).unlink()
        (self.prefix / "opt" / name).symlink_to(keg)
        self.versions[name] = [version]
        return keg

    def assert_rejected(self, fragment, shim=True):
        with self.assertRaises(ValueError) as caught:
            self.run_verify(shim)
        self.assertIn(fragment, str(caught.exception))

    def test_current_installation_passes(self):
        self.run_verify()

    def test_historical_opencv_rejected(self):
        # A consistent, fully linked historical keg (the PR #106 baseline),
        # in a catalog that still offers only 5.0 (minimum check).
        self.install_keg("opencv", "5.0.0_12")
        self.catalog["opencv"] = ("5.0.0", 12)
        self.assert_rejected("older than 5.1")

    def test_outdated_consistent_opencv_rejected(self):
        # R1: internally consistent 5.1.0_5 keg, pkg-config and linkage, but
        # the refreshed catalog offers a newer stable 5.1.1.
        self.catalog["opencv"] = ("5.1.1", 0)
        self.assert_rejected("current catalog stable formula is 5.1.1")

    def test_mismatched_formula_revision_rejected(self):
        # R1: same upstream 5.1.0, but the catalog revision moved to _6.
        self.catalog["opencv"] = ("5.1.0", 6)
        self.assert_rejected("installed 5.1.0_5 but the current catalog stable formula is 5.1.0_6")

    def test_outdated_dependency_rejected(self):
        self.catalog["tbb"] = ("2023.3.0", 0)
        self.assert_rejected("tbb: installed 2023.2.0")

    def test_outdated_flag_rejected(self):
        self.outdated = {"openblas"}
        self.assert_rejected("openblas outdated")

    def test_pinned_opencv_rejected(self):
        self.pinned = ["opencv"]
        self.assert_rejected("must not pin")

    def test_pinned_rolling_dependency_rejected(self):
        # R1: a pinned dependency (as the historical lane pins tbb) is a
        # historical pin in the rolling lane even if versions match.
        self.pinned = ["tbb"]
        self.assert_rejected("must not pin formulas: ['tbb']")

    def test_foreign_tap_rejected(self):
        original = self.tool

        def tool(*args):
            text = original(*args)
            if args[:3] == ("brew", "info", "--json=v2"):
                text = text.replace('"homebrew/core"', '"someone/pins"', 1)
            return text
        self.tool = tool
        self.assert_rejected("not homebrew/core")

    def test_incorrect_active_keg_rejected(self):
        # R1: right version installed, but opt/opencv resolves elsewhere.
        stray = self.prefix / "Cellar/opencv/5.1.0_4"
        (stray / "lib").mkdir(parents=True)
        (self.prefix / "opt/opencv").unlink()
        (self.prefix / "opt/opencv").symlink_to(stray)
        self.assert_rejected("opencv: active keg")

    def test_incorrect_dependency_active_keg_rejected(self):
        stray = self.prefix / "Cellar/hwloc/2.15.0"
        stray.mkdir(parents=True)
        (self.prefix / "opt/hwloc").unlink()
        (self.prefix / "opt/hwloc").symlink_to(stray)
        self.assert_rejected("hwloc: active keg")

    def test_pkg_config_source_outside_keg_rejected(self):
        # R1: correct version string, but opencv5.pc comes from elsewhere.
        foreign = self.prefix / "elsewhere/pkgconfig"
        foreign.mkdir(parents=True)
        (foreign / "opencv5.pc").touch()
        original = self.tool

        def tool(*args):
            if args == ("pkg-config", "--variable=pcfiledir", "opencv5"):
                return str(foreign)
            return original(*args)
        self.tool = tool
        self.assert_rejected("opencv5.pc in")

    def test_drift_after_verification_rejected(self):
        # R1: record after a successful verification, then a dependency is
        # upgraded (for example by Alire provisioning) and the catalog moves.
        scratch = self.prefix / "evidence"
        scratch.mkdir()
        recorded = scratch / "inventory.json"
        self.run_verify(record=recorded)
        self.run_verify(expect=recorded)
        self.install_keg("openblas", "0.3.35")
        self.catalog["openblas"] = ("0.3.35", 0)
        with self.assertRaises(ValueError) as caught:
            self.run_verify(expect=recorded)
        self.assertIn("drifted after verification", str(caught.exception))

    def test_catalog_identity_drift_rejected(self):
        scratch = self.prefix / "evidence"
        scratch.mkdir()
        recorded = scratch / "inventory.json"
        self.run_verify(record=recorded)
        self.tap_head = "fedcba9876543210fedcba9876543210fedcba98"
        with self.assertRaises(ValueError) as caught:
            self.run_verify(expect=recorded)
        self.assertIn("drifted after verification (catalog)", str(caught.exception))

    def test_record_contains_required_evidence(self):
        scratch = self.prefix / "evidence"
        scratch.mkdir()
        recorded = scratch / "inventory.json"
        self.run_verify(record=recorded)
        data = json.loads(recorded.read_text())
        self.assertEqual(data["expected"]["opencv"], "5.1.0_5")
        self.assertEqual(data["installed"]["opencv"], ["5.1.0_5"])
        self.assertEqual(data["catalog"]["opencv"]["tap_git_head"], self.tap_head)
        self.assertTrue(data["active_kegs"]["tbb"].endswith("Cellar/tbb/2023.2.0"))
        self.assertEqual(data["opencv5_pkg_config"], "5.1.0")
        self.assertIn(self.tbb_name, data["opencv_core_links"])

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
