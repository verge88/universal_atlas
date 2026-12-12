import tempfile
import unittest
import json
from pathlib import Path
from scripts.export_native import HEADER
from scripts.recover_gaia import recover

class GaiaRecoveryTests(unittest.TestCase):
    def test_only_verified_gaia_and_preserve_fresh(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d); catalog=root/"catalog.tsv"; near=root/"near.json"; far=root/"far.json"
            def line(i, dist, p, snr, source="ESA Gaia DR3"):
                return f"Gaia DR3 {i}\tGaia DR3 {i}\tstar\t10\t20\t{dist}\t{source}\t AppMag=12; Parallax: {p} mas; S/N: {snr}; epoch J2016.0;\n"
            catalog.write_text(HEADER+line(9007199254740993,100,10,20)+line(2,10000,.1,15)+line(3,100,10,1)+line(4,100,10,20,"HYG"),encoding="utf-8")
            self.assertEqual(recover(catalog,near,far,"verified run",minimum=1),{"near":1,"distant":1})
            self.assertEqual(json.loads(near.read_text())["objects"][0]["id"],"Gaia DR3 9007199254740993")
            self.assertEqual(json.loads(far.read_text())["objects"][0]["distance"],10000)
            self.assertEqual(recover(catalog,near,far,"other",minimum=1),{})
            self.assertEqual(json.loads(near.read_text())["source_url"],"verified run")
