import unittest
from scripts.fetch_galaxy_images import seed, image_request, valid_jpeg, legacy_request, hips_request, cutout_scale

class GalaxyImageTests(unittest.TestCase):
    def test_seed(self):
        self.assertEqual(seed("hello"), 1335831723)

    def test_real_sources(self):
        u, source = image_request(dict(id="Andromeda (M31)", ra=10.685, dec=41.269))
        self.assertIn("CDS%2FP%2FDSS2%2Fcolor", u)
        self.assertIn("fov=5", u)
        u, source = image_request(dict(id="SDSS 123", ra=120, dec=20, distance=1e8, z=.03))
        self.assertIn("dr17", u)
        self.assertIn("scale=", u)
        self.assertIsNone(image_request(dict(id="unknown", ra=0, dec=0)))

    def test_legacy(self):
        u, source = legacy_request(dict(id="DESI 123", ra=120, dec=20, distance=1e8, z=.03))
        self.assertIn("layer=ls-dr9", u)
        self.assertIn("pixscale=", u)
        self.assertIn("Legacy Imaging Surveys", source)

    def test_hips_scale(self):
        o = dict(id="DESI DR1 123", ra=120, dec=20, distance=1e8, z=.03, extent_pc=15000)
        u, source = hips_request(o)
        self.assertIn("CDS%2FP%2FDESI-Legacy-Surveys%2FDR10%2Fcolor", u)
        self.assertIn("DR10", source)
        self.assertAlmostEqual(cutout_scale(o, u), 1., places=6)
        o["distance"] = 1e9
        u, _ = hips_request(o)
        self.assertGreater(cutout_scale(o, u), 1.)

    def test_jpeg(self):
        self.assertFalse(valid_jpeg(b"<html>not an image</html>"))
        self.assertTrue(valid_jpeg(b"\xff\xd8"+b"x"*1200+b"\xff\xd9"))
