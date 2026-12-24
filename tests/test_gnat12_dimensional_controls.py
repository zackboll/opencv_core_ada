"""CORE-QUAT-001-R2 compile controls for the generic rotation packages.

Run with ADA_COMPILER=gcc-12 (or the cross compiler/GNAT 16 gcc). Full code
generation is required: semantics-only mode does not check instance bodies.

REJECTED controls must fail with their intended diagnostic and with no error
outside the control itself. ACCEPTED controls must compile; those named Gap_*
record a documented limitation of GNAT dimension checking, so that a change in
it is noticed.
"""
from pathlib import Path
import os
import re
import subprocess
import tempfile
import unittest

from dimensional_controls_cases import INSTANCES, PRELUDE
from dimensional_controls_table import ACCEPTED, REJECTED

ROOT = Path(__file__).resolve().parents[1]
COMPILER = os.environ.get("ADA_COMPILER", "gcc-12")

# GNAT 12 also reports these from the unchanged internal ABI assertions
# whenever a unit has any other error. They are not diagnostics of a control.
BASELINE_NOISE = re.compile(
    r"^opencv-internal-c_api\.ads:\d+:\d+: error: C .*size( mismatch)?$")


class DimensionalControlTests(unittest.TestCase):
    def compile(self, directory, name, declarations, statements, mode=()):
        directory = Path(directory)
        (directory / "control_instances.ads").write_text(INSTANCES)
        path = directory / (name.lower() + ".adb")
        path.write_text(PRELUDE.format(
            name=name, declarations=declarations, statements=statements))
        return subprocess.run(
            [COMPILER, "-c", "-gnatwa", *mode, f"-I{ROOT / 'src'}",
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
                    any(expected in line for line in errors), output)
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

    def test_long_long_float_follows_its_numerical_model(self):
        """x87 extended is rejected; where it is binary64 it is accepted."""
        declarations = (
            "   package LM is new OpenCV.Core.Fixed_Matrices\n"
            "     (Long_Long_Float, 3, 3);\n"
            "   package LV is new OpenCV.Core.Vectors (Long_Long_Float, 3);\n"
            "   package LQ is new OpenCV.Core.Generic_Quaternions\n"
            "     (Long_Long_Float, LM, LV);\n")
        with tempfile.TemporaryDirectory() as directory:
            probe = Path(directory) / "llf_model.adb"
            probe.write_text(
                "procedure Llf_Model is\n"
                "   pragma Compile_Time_Warning\n"
                "     (Long_Long_Float'Machine_Mantissa = 53, \"LLF64\");\n"
                "begin\n   null;\nend Llf_Model;\n")
            model = subprocess.run([COMPILER, "-c", probe.name],
                                   cwd=directory, text=True,
                                   capture_output=True)
            self.assertEqual(model.returncode, 0, model.stderr)
            result = self.compile(directory, "Long_Long_Instance",
                                  declarations, "   null;")
            output = result.stdout + result.stderr
            if "LLF64" in model.stderr:
                self.assertEqual(result.returncode, 0, output)
            else:
                self.assertNotEqual(result.returncode, 0, output)
                self.assertIn(
                    "Real_Type is neither IEEE binary32 nor IEEE binary64",
                    output)

    def test_semantics_only_mode_does_not_check_instances(self):
        expected, declarations, statements = REJECTED["Dimensioned_Matrix"]
        with tempfile.TemporaryDirectory() as directory:
            result = self.compile(directory, "Dimensioned_Matrix",
                                  declarations, statements, mode=("-gnatc",))
            self.assertEqual(result.returncode, 0,
                             result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
