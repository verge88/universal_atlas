import csv
import io
import json
import tempfile
import unittest
from pathlib import Path

from scripts.desi_dr1 import FIELDS, build, distance_error_mpc, parse, query

def sample(targetid, ra, dec, z, zerr=0.0001, survey="main", primary="true", program="dark", healpix=123):
    return dict(zip(FIELDS, [str(targetid), str(ra), str(dec), str(z), str(zerr), str(healpix),
                             survey, program, primary, "0.5"]))

class DESIDR1Tests(unittest.TestCase):
    def test_query_is_bounded_and_scientifically_filtered(self):
        sql = query(30000, 1.0)
        self.assertIn("desi_dr1.stellar_mass_emline", sql)
        self.assertIn("survey = 'main'", sql)
        self.assertIn("zcat_primary", sql)  # returned and filtered client-side
        self.assertNotIn("zcat_primary AND", sql)
        self.assertNotIn("zcat_primary = true", sql)
        self.assertIn("random_id < 1", sql)
        self.assertIn("z <= 1.6", sql)
        with self.assertRaises(ValueError):
            query(0)
        with self.assertRaises(ValueError):
            query(1000, 0)

    def test_parser_keeps_only_primary_main_survey_galaxies(self):
        stream = io.StringIO()
        writer = csv.DictWriter(stream, fieldnames=FIELDS)
        writer.writeheader()
        writer.writerows([
            sample(1001, 180, 20, .1),
            sample(1002, 181, 21, .2, survey="sv3"),
            sample(1003, 182, 22, .3, primary="false"),
            sample(1004, 183, 23, 1.7),
            sample(1005, 184, 24, .4, zerr=-1),
        ])
        rows = list(parse(stream.getvalue()))
        self.assertEqual(len(rows), 1)
        self.assertEqual(rows[0]["id"], "DESI DR1 1001")
        self.assertAlmostEqual(rows[0]["distance"] / 1e6, 418.45, places=1)
        self.assertEqual(rows[0]["survey"], "main")
        self.assertEqual(rows[0]["program"], "dark")
        self.assertIn("z=0.1", rows[0]["note"])
        with self.assertRaises(ValueError):
            list(parse(b"<html>not a TAP CSV response</html>"))

    def test_distance_uncertainty(self):
        self.assertEqual(distance_error_mpc(.2, 0), 0)
        self.assertGreater(distance_error_mpc(.2, .001), 0)
        self.assertGreater(distance_error_mpc(.1, .001), distance_error_mpc(.8, .001))

    def test_build_writes_metadata_and_acknowledgment(self):
        stream = io.StringIO()
        writer = csv.DictWriter(stream, fieldnames=FIELDS)
        writer.writeheader()
        writer.writerows(sample(100 + i, 10 + i * .01, 5, .1) for i in range(100))
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            payload = build(root / "desi.json", 100, .5, root / "credits.txt",
                            fetcher=lambda sql: stream.getvalue().encode())
            self.assertEqual(payload["returned_sources"], 100)
            self.assertEqual(len(payload["objects"]), 100)
            self.assertEqual([o["healpix"] for o in payload["objects"]], [123] * 100)
            self.assertEqual(json.loads((root / "desi.json").read_text())["release"], "DESI DR1")
            self.assertIn("Creative Commons Attribution 4.0", (root / "credits.txt").read_text())

if __name__ == "__main__":
    unittest.main()
