import unittest
from scripts.galaxies import comoving_mpc,parse,query
class GalaxyTests(unittest.TestCase):
    def test_distance(self):
        self.assertEqual(comoving_mpc(0),0)
        self.assertAlmostEqual(comoving_mpc(0.1),418.45,places=1)
        self.assertAlmostEqual(comoving_mpc(0.5),1888.63,places=1)
        self.assertGreater(comoving_mpc(.8),comoving_mpc(.5))
    def test_parser(self):
        data=b"#Table1\nsid,ra,dec,z,zErr\n1234567890123456789,90,-20,0.1,0.0001\n2,90,100,0.1,0.01\n3,90,0,nan,0.01\n"
        rows=list(parse(data))
        self.assertEqual(len(rows),1)
        self.assertEqual(rows[0]["id"],"SDSS 1234567890123456789")
        self.assertAlmostEqual(rows[0]["distance"]/1e6,418.45,places=1)
        with self.assertRaises(ValueError):list(parse(b"<html>Error</html>"))
    def test_query(self):
        self.assertIn("zWarning=0",query(0,60,2000))
        with self.assertRaises(ValueError):query(60,0,2000)
