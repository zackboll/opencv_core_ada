"""Regression tests for compare_abi_exports.sh."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

SCRIPT = Path(__file__).resolve().with_name("compare_abi_exports.sh")

# "_" and letters order differently under C and under language locales.
C_ORDER = [
    "opencv_core_mat_channel_size",
    "opencv_core_mat_channels",
    "opencv_core_mat_column_view",
    "opencv_core_mat_columns",
]
LANGUAGE_ORDER = [
    "opencv_core_mat_channels",
    "opencv_core_mat_channel_size",
    "opencv_core_mat_columns",
    "opencv_core_mat_column_view",
]


class CompareAbiExportsTests(unittest.TestCase):
    def compare(self, baseline, current, locale="C"):
        with tempfile.TemporaryDirectory() as work:
            paths = []
            for name, symbols in (("baseline", baseline), ("current", current)):
                path = Path(work, name + ".txt")
                path.write_text("".join(s + "\n" for s in symbols))
                paths.append(str(path))
            return subprocess.run(
                ["sh", str(SCRIPT), *paths], text=True, capture_output=True,
                env={**os.environ, "LC_ALL": locale})

    def test_input_order_and_caller_locale_do_not_matter(self):
        for baseline in (C_ORDER, LANGUAGE_ORDER, C_ORDER[::-1]):
            for locale in ("C", "en_US.UTF-8"):
                with self.subTest(baseline=baseline[0], locale=locale):
                    result = self.compare(baseline, C_ORDER, locale)
                    self.assertEqual(result.returncode, 0, result.stderr)
                    self.assertEqual(result.stderr, "")
                    self.assertIn("missing baseline exports: none",
                                  result.stdout)
                    self.assertIn("added: 0", result.stdout)

    def test_missing_export_fails_and_is_named(self):
        result = self.compare(LANGUAGE_ORDER, C_ORDER[1:])
        self.assertEqual(result.returncode, 1)
        self.assertIn("missing baseline exports: 1\n" + C_ORDER[0],
                      result.stdout)

    def test_added_export_is_counted_and_accepted(self):
        result = self.compare(C_ORDER[1:], LANGUAGE_ORDER)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("added: 1", result.stdout)

    def test_empty_inputs_are_errors(self):
        for baseline, current in (([], C_ORDER), (C_ORDER, [])):
            with self.subTest(baseline=len(baseline)):
                result = self.compare(baseline, current)
                self.assertEqual(result.returncode, 2)


if __name__ == "__main__":
    unittest.main()
