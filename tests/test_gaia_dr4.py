import csv
import io
import json
import tempfile
import unittest
from pathlib import Path
from scripts.gaia_dr4 import FIELDS,build,convert,query

def sample(sid,ra,dec,parallax=10,error=.5):
    return {"source_id":str(sid),"designation":f"Gaia DR4 {sid}","ref_epoch":"2017.5",
            "ra":str(ra),"dec":str(dec),"parallax":str(parallax),"parallax_error":str(error),
            "parallax_over_error":str(parallax/error),"phot_g_mean_mag":"12.5","bp_rp":"0.8",
            "pmra":"25.0","pmdec":"-12.0","radial_velocity":"18.5",
            "astrometry_origin":"all_source_astrometry","unreliable_astrometry":"false","random_index":str(sid)}

class GaiaDR4Tests(unittest.TestCase):
    def test_query_uses_dr4_and_random_subset(self):
        sql=query(1234,1000000)
        self.assertIn("gaiadr4.gaia_source",sql)
        self.assertIn("random_index < 1000000",sql)
        self.assertIn("parallax / parallax_error >= 10",sql)
        self.assertIn("ref_epoch",sql)
        self.assertNotIn("gaiadr3",sql)
        with self.assertRaises(ValueError): query(0)
    def test_convert_preserves_astrometry(self):
        obj=convert(sample(123,270,20))
        self.assertEqual(obj["id"],"Gaia DR4 123")
        self.assertEqual(obj["source"],"ESA Gaia DR4")
        self.assertAlmostEqual(obj["distance"],100)
        self.assertEqual(obj["epoch_jyear"],2017.5)
        self.assertEqual(obj["pmra_masyr"],25)
        self.assertEqual(obj["pmdec_masyr"],-12)
        self.assertEqual(obj["radial_velocity_kms"],18.5)
        self.assertIsNone(convert(sample(124,10,0,10,2)))
        self.assertIsNone(convert(sample(125,10,0,-1,.1)))
    def test_build_writes_json_and_healpix_sorted_csv(self):
        buffer=io.StringIO();writer=csv.DictWriter(buffer,fieldnames=FIELDS)
        writer.writeheader();writer.writerows([sample(300,10,0),sample(100,20,1)])
        fetcher=lambda adql,limit:buffer.getvalue().encode()
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);payload=build(2,root/"gaia.json",root/"gaia.csv",1000,fetcher)
            self.assertEqual(len(payload["objects"]),2)
            self.assertEqual(payload["objects"][0]["id"],"Gaia DR4 100")
            with (root/"gaia.csv").open(newline="") as stream: exported=list(csv.DictReader(stream))
            self.assertEqual([r["source_id"] for r in exported],["100","300"])
            self.assertEqual(json.loads((root/"gaia.json").read_text())["release"],"Gaia DR4")
if __name__=="__main__": unittest.main()
