import io
import json
from pathlib import Path
import tempfile
import unittest
from scripts.install_scientific_maps import download,sha256,earth_tile_bounds

class Response(io.BytesIO):
    def __init__(self,data,status,headers,url):
        super().__init__(data)
        self.status=status
        self.headers=headers
        self.url=url
    def geturl(self):return self.url

class ScientificDownloadTests(unittest.TestCase):
    def test_earth_tile_layout(self):
        self.assertEqual(earth_tile_bounds('A1'),(-180,90))
        self.assertEqual(earth_tile_bounds('D2'),(90,0))
        self.assertEqual(len({earth_tile_bounds(a+str(b)) for a in 'ABCD' for b in (1,2)}),8)
        with self.assertRaises(ValueError):earth_tile_bounds('E1')
    def test_resume_with_validator(self):
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)/"source.tif"
            path.with_suffix(".part").write_bytes(b"abc")
            path.with_suffix(".resume.json").write_text(json.dumps({"url":"https://example.test/a","validator":'"v1"',"total":6}))
            def opener(req,timeout):
                self.assertEqual(req.get_header("Range"),"bytes=3-")
                self.assertEqual(req.get_header("If-range"),'"v1"')
                return Response(b"def",206,{"Content-Range":"bytes 3-5/6","Content-Length":"3","ETag":'"v1"'},req.full_url)
            result=download("https://example.test/a",path,lambda s:None,opener)
            self.assertEqual(path.read_bytes(),b"abcdef")
            self.assertEqual(result["sha256"],sha256(path))
            self.assertFalse(path.with_suffix(".part").exists())
            def never(req,timeout):self.fail("valid cached source should not download")
            self.assertEqual(result,download("https://example.test/a",path,lambda s:None,never))

    def test_server_ignores_range(self):
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)/"source.tif"
            path.with_suffix(".part").write_bytes(b"old")
            path.with_suffix(".resume.json").write_text(json.dumps({"url":"https://example.test/a","validator":'"v1"',"total":6}))
            def opener(req,timeout):return Response(b"newmap",200,{"Content-Length":"6","ETag":'"v2"'},req.full_url)
            download("https://example.test/a",path,lambda s:None,opener)
            self.assertEqual(path.read_bytes(),b"newmap")

    def test_partial_not_published(self):
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)/"source.tif"
            def opener(req,timeout):return Response(b"abc",200,{"Content-Length":"6","ETag":'"v1"'},req.full_url)
            with self.assertRaises(IOError):
                download("https://example.test/a",path,lambda s:None,opener)
            self.assertFalse(path.exists())
            self.assertEqual(path.with_suffix(".part").read_bytes(),b"abc")

if __name__=="__main__":unittest.main()
