import sys
import tempfile
import unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[3]))
import numpy as np
from PIL import Image
from scripts.build_surface_pages import build,sample_page,tiles,SIDE,RES

class SurfacePages(unittest.TestCase):
    def test_sibling_borders(self):
        src=np.zeros((256,512,3),dtype=np.uint8)
        src[...,0]=np.arange(512,dtype=np.int32)[None,:]%256
        src[...,1]=np.arange(256,dtype=np.uint8)[:,None]
        level=list(tiles(1))[1][1]
        a=sample_page(src,level[0]);b=sample_page(src,level[1])
        np.testing.assert_array_equal(a[:,-2:],b[:,:2])
        c=sample_page(src,level[2])
        np.testing.assert_array_equal(a[-2:,:],c[:2,:])
    def test_constant_and_depth(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);source=root/"test.png";out=root/"pages"
            Image.new("RGB",(1024,512),(31,129,211)).save(source)
            self.assertEqual(build(source,out),30)
            self.assertEqual((out/"index.txt").read_text(),"UA-COLOR-1 1 1024 512\n")
            files=list(out.glob("*.rgba"))
            self.assertEqual(len(files),30)
            for file in files:
                a=np.frombuffer(file.read_bytes(),dtype=np.uint8).reshape((SIDE,SIDE,4))
                self.assertTrue(np.all(a==[31,129,211,255]))
    def test_mirror_urls(self):
        from scripts.fetch_planet_textures import candidates,validated
        from io import BytesIO
        item={"url":"https://www.solarsystemscope.com/textures/download/2k_earth_daymap.jpg"}
        urls=list(candidates(item))
        self.assertIn("Solarsystemscope_texture_2k_earth_daymap.jpg",urls[0])
        self.assertIn(item["url"],urls)
        self.assertEqual(len(set(urls)),4)
        with self.assertRaises((ValueError,OSError)):
            validated(b"<html>not an image</html>")
        image=BytesIO()
        Image.new("RGB",(2048,1024)).save(image,format="JPEG")
        self.assertEqual(validated(image.getvalue()),(2048,1024))
    def test_cube_seam_direction(self):
        # +X left edge and +Z right edge share the same direction.
        src=np.zeros((256,512,3),dtype=np.uint8)
        src[...,0]=np.arange(512,dtype=np.int32)[None,:]%256
        a=sample_page(src,list(tiles(0))[0][1][0])
        b=sample_page(src,list(tiles(0))[0][1][4])
        # Average the two texels straddling each physical edge, allowing projection curvature.
        self.assertLess(float(np.max(np.abs(a[:,:2,:3].astype(float).mean(1)-b[:,-2:,:3].astype(float).mean(1)))),2.)
if __name__=="__main__":unittest.main()
