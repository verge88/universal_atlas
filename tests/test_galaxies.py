import unittest
from scripts.galaxies import query, parse

class SDSSCatalogTests(unittest.TestCase):
    def test_query_uses_local_tap_and_scientific_filters(self):
        sql = query(0, 60, 500)
        self.assertIn("sdss_dr17.specobjall", sql)
        self.assertIn("class='GALAXY'", sql)
        self.assertIn("zwarning=0", sql)
        self.assertIn("ra >= 0", sql)
        self.assertIn("ra < 60", sql)

    def test_parser_accepts_case_insensitive_csv_headers(self):
        payload = "SID,RA,DEC,Z,ZERR\n12345,180,20,0.1,0.0001\nbad,0,0,0.2,0.1\n"
        records = list(parse(payload))
        self.assertEqual(len(records), 1)
        self.assertEqual(records[0]["id"], "SDSS 12345")
        self.assertEqual(records[0]["source"], "SDSS DR17 / SpecObjAll")
        self.assertGreater(records[0]["distance"], 0)

if __name__ == "__main__":
    unittest.main()
