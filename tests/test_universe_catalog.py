import unittest
import tempfile
import json
import gzip
from pathlib import Path
from scripts.fetch_universe import redshift_pc, galaxy_record, cosmological_record, cluster_record, pulsar_record, simbad_record
from scripts.export_native import export
from scripts.gaia import query, convert
from scripts import fetch_universe as universe
from unittest.mock import patch

class ObservedCatalogTests(unittest.TestCase):
    def test_distances(self):
        self.assertAlmostEqual(redshift_pc(.1)/1e6,418.45,places=1)
        self.assertGreater(redshift_pc(7),redshift_pc(2))
        self.assertLess(redshift_pc(20),15e9)
        for z in (0,-1,float("nan"),21):
            with self.assertRaises(ValueError): redshift_pc(z)
    def test_catalog_conversions(self):
        row=dict(name="123",ra="90",dec="-30",distance="10",size="1",morph="3",sdss="9007199254740993")
        galaxy=galaxy_record(row)
        self.assertEqual(galaxy["distance"],10e6)
        self.assertEqual(galaxy["aliases"],["SDSS 9007199254740993"])
        self.assertAlmostEqual(galaxy["extent_pc"],2908.88,places=1)
        self.assertEqual(pulsar_record(dict(row,period=".1"))["distance"],10000)
        self.assertEqual(cluster_record(dict(row,parallax="2",error=".1"))["distance"],500)
        self.assertIsNone(cluster_record(dict(row,parallax="2",error="1")))
        self.assertIsNone(galaxy_record(dict(row,distance="nan")))
        self.assertIsNone(cosmological_record(dict(row,z=""),"quasar","Test"))
        self.assertEqual(simbad_record(dict(main_id="PN",ra="1",dec="2",otype="PN",dist="2",unit="kpc"))["distance"],2000)
    def test_simbad_distance_query_uses_unqualified_order_alias(self):
        fixture=[dict(main_id=f"PN {i}", ra="1", dec="2", otype="PN", dist="2",
                      dist_unit="kpc", bibcode="2024A&A") for i in range(10)]
        with patch.object(universe,"tap",return_value=fixture) as tap:
            objects=universe.fetch_vizier("simbad")
        endpoint, query, limit=tap.call_args.args
        self.assertEqual(endpoint,universe.SIMBAD)
        self.assertIn("d.bibcode AS bibcode",query)
        self.assertIn("ORDER BY bibcode DESC",query)
        self.assertNotIn("ORDER BY d.",query)
        self.assertEqual(len(objects),10)
        self.assertEqual(objects[0]["distance"],2000)
        self.assertEqual(objects[0]["source"],"SIMBAD / 2024A&A")

    def test_native_export(self):
        galaxy=galaxy_record(dict(name="123",ra="90",dec="0",distance="10",size="1",sdss="42"))
        quasar=cosmological_record(dict(name="Q",ra="10",dec="20",z="7"),"quasar","Test")
        with tempfile.TemporaryDirectory() as directory:
            root=Path(directory)
            src=root/"src.json"
            src.write_text(json.dumps({"objects":[galaxy,quasar,dict(galaxy,id="SDSS 42",aliases=[])]}))
            counts=export([src],root/"catalog.tsv")
            self.assertEqual(counts["galaxy"],1)
            self.assertEqual(counts["quasar"],1)
            self.assertIn("ExtentPc=", (root/"catalog.tsv").read_text())
    def test_published_mirrors(self):
        with patch.object(universe,"public_bytes",return_value=b"00424433+4116074 0.82 8.15 4.22e-15 1 1\n"):
            item=next(universe.nanograv_galaxies())
            self.assertAlmostEqual(item["ra"],10.684708,places=5)
            self.assertAlmostEqual(item["distance"],820000)
        with patch.object(universe,"public_bytes",return_value=b"Group_ID,Other Names,Ra,Dec,Nmem,Co_Moving_Distance,R200\n1,-,10,20,5,133.5,0.53\n"):
            item=next(universe.lambert_groups())
            self.assertEqual(item["distance"],133500000)
            self.assertEqual(item["extent_pc"],530000)
        with patch.object(universe,"public_bytes",return_value=b"#,NAME,,PSRJ,,RAJD,,DECJD,,P0,,,DIST,\n1,J0002+6216,ref,J0002+6216,ref,0.74238,0.1,62.26928,0.1,.115,0.1,ref,6.357,\n"):
            item=next(universe.mirrored_pulsars())
            self.assertAlmostEqual(item["distance"],6357)
    def test_athyg_catalogue(self):
        fixture="id,hyg,ra,dec,dist,proper,hip,tyc,mag,absmag,ci,mag_src,dist_src\n1,42,6,20,100,,123,1-2-3,11,6,.5,T,GAIA_DR3\n"
        with patch.object(universe,"public_bytes",return_value=gzip.compress(fixture.encode())):
            item=next(universe.athyg_stars())
            self.assertEqual(item["ra"],90)
            self.assertEqual(item["distance"],100)
            self.assertEqual(item["aliases"],["HYG 42"])
            self.assertAlmostEqual(item["color_index"],.425)
    def test_distant_gaia(self):
        self.assertIn("parallax < 1",query(100000,True))
        row=dict(source_id="9007199254740993",ra="0",dec="0",parallax=".1",parallax_over_error="10",phot_g_mean_mag="12")
        self.assertEqual(convert(row)["distance"],10000)
