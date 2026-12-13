import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3]))
from scripts.fetch_minor import convert, DWARF_RADII_KM

class MinorCatalogTests(unittest.TestCase):
    def make_row(self, designation, diameter=None):
        return {
            "spkid": str(20_000_000 + int(designation)),
            "pdes": designation,
            "full_name": f"{designation} test dwarf",
            "epoch": "2461200.5",
            "a": "39.6",
            "e": "0.252",
            "i": "17.1",
            "om": "110.0",
            "w": "114.0",
            "ma": "38.7",
            "diameter": diameter,
        }

    def test_missing_diameters_use_published_mean_radius_scale(self):
        for designation, radius in DWARF_RADII_KM.items():
            with self.subTest(designation=designation):
                row = convert(self.make_row(designation), "asteroid")
                self.assertIsNotNone(row)
                self.assertEqual(row[2], "dwarf")
                self.assertAlmostEqual(row[-1], radius, places=6)

    def test_reported_diameter_takes_precedence(self):
        row = convert(self.make_row("134340", "2400"), "asteroid")
        self.assertEqual(row[2], "dwarf")
        self.assertAlmostEqual(row[-1], 1200.0)

    def test_non_dwarf_without_diameter_remains_unmeasured(self):
        row = self.make_row("90377")
        row["full_name"] = "90377 Sedna"
        result = convert(row, "asteroid")
        self.assertEqual(result[2], "asteroid")
        self.assertEqual(result[-1], 0.0)

if __name__ == "__main__":
    unittest.main()
