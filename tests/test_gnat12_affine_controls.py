"""CORE-AFFINE-001-R3 compile controls for the generic affine package.

Run with ADA_COMPILER=gcc-12 (or the cross compiler/GNAT 16 gcc). Full code
generation is required: semantics-only mode does not check instance bodies.

REJECTED controls must fail with their intended diagnostic and with no error
outside the control itself. ACCEPTED controls must compile; those named Gap_*
record a documented limitation of GNAT dimension checking.
"""
from pathlib import Path
import os
import re
import subprocess
import tempfile
import unittest

from affine_controls_cases import INSTANCES, PRELUDE
from affine_controls_table import ACCEPTED, REJECTED
from test_gnat12_dimensional_controls import BASELINE_NOISE

ROOT = Path(__file__).resolve().parents[1]
COMPILER = os.environ.get("ADA_COMPILER", "gcc-12")


class AffineControlTests(unittest.TestCase):
    def compile(self, directory, name, declarations, statements):
        directory = Path(directory)
        (directory / "control_instances.ads").write_text(INSTANCES)
        path = directory / (name.lower() + ".adb")
        path.write_text(PRELUDE.format(
            name=name, declarations=declarations, statements=statements))
        return subprocess.run(
            [COMPILER, "-c", "-gnatwa", f"-I{ROOT / 'src'}",
             f"-I{ROOT / 'src/internal'}", f"-I{ROOT / 'tests/src'}",
             path.name], cwd=directory, text=True, capture_output=True)

    def test_rejected_with_intended_diagnostic_only(self):
        for name, (expected, declarations, statements) in REJECTED.items():
            with self.subTest(name), tempfile.TemporaryDirectory() as directory:
                result = self.compile(directory, name, declarations,
                                      statements)
                output = result.stdout + result.stderr
                self.assertNotEqual(result.returncode, 0, output)
                errors = [line for line in output.splitlines()
                          if ": error: " in line
                          and not BASELINE_NOISE.match(line)]
                self.assertTrue(
                    any(re.search(expected, line) for line in errors), output)
                for line in errors:
                    self.assertTrue(
                        line.startswith(name.lower() + ".adb:"), output)

    def test_accepted(self):
        for name, (declarations, statements) in ACCEPTED.items():
            with self.subTest(name), tempfile.TemporaryDirectory() as directory:
                result = self.compile(directory, name, declarations,
                                      statements)
                self.assertEqual(result.returncode, 0,
                                 result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
