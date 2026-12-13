import sys
import unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[3]))
import numpy as np
import trimesh
from scripts.fetch_minor_shapes import radial_map

class MinorShapes(unittest.TestCase):
    def test_sphere(self):
        mesh=trimesh.creation.icosphere(subdivisions=3)
        rgb,bound=radial_map(mesh,64)
        self.assertEqual(rgb.shape,(32,64,3))
        self.assertTrue(1.0<bound<1.02)
        decoded=(rgb[...,0].astype(float)*256+rgb[...,1])/65535.
        self.assertGreater(decoded.min(),.99)
    def test_elongated(self):
        mesh=trimesh.creation.icosphere(subdivisions=3)
        mesh.apply_scale([2,1,.75])
        rgb,bound=radial_map(mesh,128)
        self.assertGreater(bound,1.6)
        decoded=(rgb[...,0].astype(float)*256+rgb[...,1])/65535.
        self.assertLess(decoded.min(),.4)
        self.assertGreater(decoded.max(),.98)
    def test_invalid(self):
        mesh=trimesh.creation.icosphere(subdivisions=1)
        mesh.apply_translation([10,0,0])
        with self.assertRaises(ValueError):
            radial_map(mesh,32)
if __name__=="__main__":
    unittest.main()
