import json
import tempfile
import unittest
from pathlib import Path

from scripts.export_native import export

def obj(id, ra, dec, z, source):
    return {"id": id, "name": id, "kind": "galaxy", "ra": ra, "dec": dec,
            "z": z, "z_error": .0001, "distance": 400_000_000,
            "source": source, "distance_type": "comoving_mpc_flat_LCDM",
            "note": f"z={z}; zerr=0.0001;"}

class ExportGalaxyTests(unittest.TestCase):
    def test_cross_survey_dedup_keeps_redshift_distinct_projected_pair(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            desi = root / "desi.json"
            sdss = root / "sdss.json"
            output = root / "catalog.tsv"
            desi.write_text(json.dumps({"objects": [
                obj("DESI DR1 1", 10, 10, .1, "DESI DR1"),
                obj("DESI DR1 2", 10.1, 10, .5, "DESI DR1"),
            ]}))
            # 0.36 arcsec away with consistent z: duplicate; same sky but different z: distinct.
            sdss.write_text(json.dumps({"objects": [
                obj("SDSS 1", 10 + .0001, 10, .1001, "SDSS DR17"),
                obj("SDSS 2", 10 + .0001, 10, .9, "SDSS DR17"),
            ]}))
            counts = export([desi, sdss], output)
            self.assertEqual(counts["galaxy"], 3)
            rows = output.read_text().splitlines()[1:]
            self.assertEqual(len(rows), 3)
            self.assertTrue(any(row.startswith("DESI DR1 1\t") for row in rows))
            self.assertFalse(any(row.startswith("SDSS 1\t") for row in rows))
            self.assertTrue(any(row.startswith("SDSS 2\t") for row in rows))
            self.assertIn("z=0.1;", output.read_text())

if __name__ == "__main__":
    unittest.main()
