import csv
import json
import math
import tempfile
import unittest
from pathlib import Path
from scripts.export_openspace import export, position, ROOT

class OpenSpaceTest(unittest.TestCase):
    def test_axes(self):
        for actual, expected in zip(position(90, 0, 2, "equatorial"), (0, 2, 0)):
            self.assertAlmostEqual(actual, expected)
        for actual, expected in zip(position(90, 23.439291111, 2), (0, 2, 0)):
            self.assertAlmostEqual(actual, expected)
    def test_scale(self):
        for frame in ("equatorial", "ecliptic"):
            for distance in (1e-8, 1.3, 1e9):
                self.assertTrue(math.isclose(math.hypot(*position(237, -60, distance, frame)), distance, rel_tol=1e-12))
    def test_invalid(self):
        with self.assertRaises(ValueError):
            position(0, 91, 1)
    def test_export(self):
        with tempfile.TemporaryDirectory() as folder:
            out = Path(folder)
            counts = export(ROOT / "site/seed.json", out)
            self.assertEqual(sum(counts.values()), 16)
            self.assertEqual(counts["planet"], 2)
            with (out / "stars.csv").open() as f:
                self.assertEqual(len(list(csv.DictReader(f))), counts["star"])
            self.assertTrue((out / "universal_atlas.asset").exists())
            self.assertEqual(json.loads((out / "manifest.json").read_text())["unit"], "pc")
