import csv
import gzip
import tempfile
import unittest
from pathlib import Path
from scripts.import_gaia_dr4 import build

FIELDS=["source_id","designation","ref_epoch","ra","dec","parallax","parallax_error",
        "parallax_over_error","phot_g_mean_mag","bp_rp","pmra","pmdec","radial_velocity",
        "astrometry_origin","unreliable_astrometry","random_index"]
def row(sid,ra,parallax="10",error="0.5"):
    return dict(zip(FIELDS,[str(sid),f"Gaia DR4 {sid}","2017.5",str(ra),"0",parallax,error,"20",
        "12.5","0.8","25","-12","18.5","all_source_astrometry","false",str(sid)]))
class GaiaDR4ImportTests(unittest.TestCase):
    def test_builds_streaming_pages_and_keeps_angular_rows(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);source=root/"sample.csv"
            with source.open("w",newline="") as stream:
                writer=csv.DictWriter(stream,fieldnames=FIELDS);writer.writeheader()
                writer.writerows([row(100,10),row(200,20),row(300,30,"-1","0.2")])
            out=root/"out";result=build([source],out,page_size=100)
            self.assertEqual(result["release"],"Gaia DR4")
            self.assertEqual(result["angular_sources"],3)
            self.assertEqual(result["three_dimensional_sources"],2)
            self.assertEqual(result["pages"],1)
            self.assertTrue((out/"index.tsv").read_text().startswith("UA-GAIA-PAGES-2\tDR4\n"))
            page=next(p for p in out.glob("*.tsv") if p.name!="index.tsv");text=page.read_text()
            self.assertIn("Gaia DR4 100",text);self.assertIn("Epoch=2017.5",text);self.assertIn("PMRA=25",text)
            sidecar=next(out.glob("*.angular.csv.gz"))
            with gzip.open(sidecar,"rt",newline="") as stream:self.assertEqual(len(list(csv.DictReader(stream))),3)
    def test_rejects_unsorted_shards(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);source=root/"bad.csv"
            with source.open("w",newline="") as stream:
                writer=csv.DictWriter(stream,fieldnames=FIELDS);writer.writeheader()
                writer.writerows([row(200,10),row(100,20)])
            with self.assertRaises(ValueError):build([source],root/"out",page_size=100)
if __name__=="__main__": unittest.main()
