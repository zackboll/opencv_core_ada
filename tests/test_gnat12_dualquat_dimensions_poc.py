"""Compile the dual-coefficient/unit proof of concept with GNAT code generation.

Run with ADA_COMPILER=gcc-12 or with a GNAT 16 gcc on PATH. A semantics-only
compile does not check the dimensions of expressions in the generic body.
"""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
PROBE = ROOT / "tests" / "probes" / "dualquat_dimensions_poc.adb"
COMPILER = os.environ.get("ADA_COMPILER", "gcc-12")


class DualquatDimensionTests(unittest.TestCase):
    def compile(self, source):
        with tempfile.TemporaryDirectory() as directory:
            probe = Path(directory) / PROBE.name
            probe.write_text(source)
            return subprocess.run(
                [COMPILER, "-c", "-gnatwa", "-gnatwe", f"-I{ROOT / 'src'}",
                 f"-I{ROOT / 'src' / 'internal'}", probe.name],
                cwd=directory, capture_output=True, text=True, check=False,
            )

    def test_length_coefficients_and_unit(self):
        result = self.compile(PROBE.read_text())
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_wrong_coefficient_dimension(self):
        # Keep the executable sample valid for either dimension: only the
        # package body's unit conversion should reject the mismatched type.
        source = PROBE.read_text().replace(
            "Vectors (Length, 4)", "Vectors (Speed, 4)"
        ).replace(
            "(m, 2.0 * m, 3.0 * m, 4.0 * m)", "(others => m / s)"
        ).replace(
            "abs (Back (1) - Value (1)) > 0.001 * m",
            "abs (P.Encode (Back).X - Raw.X) > 0.001",
        )
        result = self.compile(source)
        self.assertNotEqual(result.returncode, 0, result.stderr)
        self.assertIn("dimensions mismatch in assignment", result.stderr)

    def test_wrong_unit_dimension(self):
        source = PROBE.read_text().replace(
            "(others => Millimetre)", "(others => s)"
        )
        result = self.compile(source)
        self.assertNotEqual(result.returncode, 0, result.stderr)
        self.assertIn("dimensions mismatch in array aggregate", result.stderr)
        self.assertIn("expected dimension [L], found [T]", result.stderr)


if __name__ == "__main__":
    unittest.main()
