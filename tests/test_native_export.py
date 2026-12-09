import unittest
import tempfile
from pathlib import Path
from scripts.export_native import export, ROOT, HEADER
class NativeExportTests(unittest.TestCase):
    def test_seed(self):
        with tempfile.TemporaryDirectory() as d:
            out=Path(d)/"catalog.tsv"
            counts=export([ROOT/"site/seed.json",ROOT/"site/seed.json"],out)
            self.assertEqual(sum(counts.values()),17)
            lines=out.read_text().splitlines()
            self.assertEqual(lines[0],HEADER.strip())
            self.assertEqual(len(lines),18)
            self.assertTrue(all(len(line.split("\t"))==8 for line in lines[1:]))
