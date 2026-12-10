import csv
import gzip
import json
import tempfile
import unittest
from pathlib import Path
from scripts.import_gaia_archive import convert, FIELDS
from scripts.fetch_minor import convert as minor

class ArchiveTest(unittest.TestCase):
    def test_distance_selection_and_resume(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);out=root/"out";out.mkdir()
            p=root/"GaiaSource_000000-000001.csv.gz"
            with gzip.open(p,"wt",newline="") as f:
                w=csv.DictWriter(f,fieldnames=FIELDS);w.writeheader()
                for sid,par,snr in [("9007199254740993","10","20"),("9007199254740994","",""),("9007199254740995","-1","-2")]:
                    w.writerow(dict(source_id=sid,ra=90,dec=0,parallax=par,parallax_over_error=snr,phot_g_mean_mag=12,bp_rp=1))
            meta=convert(p,out,100)
            self.assertEqual((meta["sources"],meta["3d"]),(3,1))
            page=out/meta["pages"][0][0]
            self.assertIn("Gaia DR3 9007199254740993",page.read_text())
            self.assertIn("\t100.0\t",page.read_text())
            self.assertAlmostEqual(meta["pages"][0][-1],-100)
            self.assertEqual(convert(p,out,100),meta)
            with gzip.open(out/(p.name.removesuffix(".csv.gz")+".angular.csv.gz"),"rt") as f:self.assertEqual(len(list(csv.DictReader(f))),3)
    def test_minor_elements(self):
        r=dict(spkid="20000001",pdes="1",full_name="Ceres",epoch=2460000,a=2.77,e=.08,i=10.6,om=80,w=73,ma=1,diameter=939)
        row=minor(r,"asteroid")
        self.assertEqual(row[2],"dwarf")
        self.assertEqual(row[-1],469.5)
        self.assertIsNone(minor(dict(r,e=1.1),"comet"))
