import csv
import io
import json
import tempfile
import unittest
from pathlib import Path
from scripts.gaia import query, convert, build

def sample(sid, ra, dec, parallax=10, snr=20):
    return {"source_id": str(sid), "ra": str(ra), "dec": str(dec),
            "parallax": str(parallax), "parallax_over_error": str(snr),
            "phot_g_mean_mag": "12.5", "bp_rp": "0.8"}

class GaiaDR3Tests(unittest.TestCase):
    def test_query_uses_data_lab_and_esa_dr3_schemas(self):
        sql = query(1000)
        self.assertIn("gaia_dr3.gaia_source", sql)
        self.assertIn("random_index < 10000000", sql)
        self.assertIn("parallax_over_error >= 10", sql)
        self.assertNotIn("in_galaxy_candidates", sql)
        esa_sql = query(1000, "gaiadr3.gaia_source")
        self.assertIn("FROM gaiadr3.gaia_source", esa_sql)

    def test_convert_preserves_gaia_astrometry(self):
        obj = convert(sample(123, 270, 20))
        self.assertEqual(obj["id"], "Gaia DR3 123")
        self.assertEqual(obj["source"], "ESA Gaia DR3")
        self.assertAlmostEqual(obj["distance"], 100)
        self.assertEqual(obj["epoch"], 2016.0)
        self.assertEqual(obj["bp_rp"], 0.8)
        self.assertIsNone(convert(sample(124, 10, 0, parallax=-1)))

    def test_build_writes_prebundled_json_from_sample_response(self):
        buffer = io.StringIO()
        writer = csv.DictWriter(buffer, fieldnames=["source_id","ra","dec","parallax","parallax_over_error","phot_g_mean_mag","bp_rp"])
        writer.writeheader()
        writer.writerows([sample(100, 10, 0), sample(200, 20, 1)])
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "gaia.json"
            payload = build(2, out, fetcher=lambda sql, limit: buffer.getvalue().encode())
            self.assertEqual(len(payload["objects"]), 2)
            self.assertEqual(payload["access_method"], "injected test source")
            self.assertEqual(json.loads(out.read_text())["release"], "Gaia DR3")

if __name__ == "__main__":
    unittest.main()
