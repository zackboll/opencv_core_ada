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


class CompileControl(unittest.TestCase):
    def compile(self, source, name=PROBE.name):
        with tempfile.TemporaryDirectory() as directory:
            probe = Path(directory) / name
            probe.write_text(source)
            return subprocess.run(
                [COMPILER, "-c", "-gnatwa", "-gnatwe", f"-I{ROOT / 'src'}",
                 f"-I{ROOT / 'src' / 'internal'}", probe.name],
                cwd=directory, capture_output=True, text=True, check=False,
            )


class DualquatDimensionTests(CompileControl):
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


class PublicDualquatDimensionTests(CompileControl):
    EXAMPLE = ROOT / "tests" / "probes" / "dimensional_dualquat_example.adb"

    def control(self, old=None, new=None):
        source = self.EXAMPLE.read_text()
        if old is not None:
            self.assertIn(old, source)
            source = source.replace(old, new)
        return self.compile(source, self.EXAMPLE.name)

    def test_public_mks_instance(self):
        result = self.control()
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_public_instance_rejects_wrong_dual_dimension(self):
        source = self.EXAMPLE.read_text().replace("(Length, 4)", "(Speed, 4)")
        # Keep the example's coefficient comparison valid for the mutated
        # dimension, so only the generic boundary can reject the instance.
        source = source.replace(
            "abs (Coeff.Dual (1) - 0.5 * m) > 1.0E-12 * m",
            "abs (Coeff.Dual (1) - 0.5 * m / s) > 1.0E-12 * m / s",
        )
        result = self.compile(source, self.EXAMPLE.name)
        self.assertNotEqual(result.returncode, 0, result.stderr)
        self.assertIn("dimensions mismatch in assignment", result.stderr)

    def test_public_instance_rejects_wrong_unit(self):
        result = self.control("0.001 * m", "0.001 * s")
        self.assertNotEqual(result.returncode, 0, result.stderr)
        self.assertIn("expected dimension [L], found [T]", result.stderr)

    def test_public_instance_rejects_incompatible_vector_package(self):
        result = self.control("(Length, 4)", "(Length, 3)")
        self.assertNotEqual(result.returncode, 0, result.stderr)
        self.assertIn("does not match formal", result.stderr)

    def test_public_instance_rejects_constrained_rotation_precision(self):
        source = self.EXAMPLE.read_text().replace(
            "package Matrices is new", "subtype Narrow is Mks_Type range -2.0 .. 2.0;\n"
            "   package Matrices is new", 1,
        )
        # Force a constrained subtype through the shared quaternion instance.
        source = source.replace("(Mks_Type, 3, 3)", "(Narrow, 3, 3)")
        source = source.replace("(Mks_Type, 3)", "(Narrow, 3)")
        source = source.replace("(Mks_Type, Matrices, Directions)",
                                "(Narrow, Matrices, Directions)")
        result = self.compile(source, self.EXAMPLE.name)
        self.assertNotEqual(result.returncode, 0, result.stderr)
        self.assertIn("Real_Type must not have a range constraint", result.stderr)


if __name__ == "__main__":
    unittest.main()
