import json
import tempfile
import unittest
from pathlib import Path
from scripts.tiles import build, xyz
from scripts.gaia import convert, query
class TileTests(unittest.TestCase):
    def test_octree(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d); src=root/"input.json"; out=root/"tiles"
            stars=[dict(id=str(i),name=str(i),kind="star",ra=i*36,dec=0,distance=10,source="fixture") for i in range(10)]
            src.write_text(json.dumps(dict(label="fixture",objects=stars)))
            m=build(src,out,cap=2)
            def leaf(n):
                pts=json.loads((out/n["file"]).read_text())
                self.assertLessEqual(len(pts),2)
                for p in pts:
                    self.assertTrue(all(abs(p[i]-n["center"][i])<=n["half"]+1e-8 for i in range(3)))
                return sum([leaf(c) for c in n["children"]],[]) if n["children"] else [p[4] for p in pts]
            self.assertEqual(sorted(leaf(m["root"])),sorted(o["id"] for o in stars))
            self.assertEqual(m["leaf_coverage"],10)
    def test_gaia(self):
        row=dict(source_id="1234567890123456789",ra="90",dec="0",parallax="10",parallax_over_error="20",phot_g_mean_mag="11",bp_rp="1")
        obj=convert(row)
        self.assertEqual(obj["distance"],100)
        self.assertEqual(obj["id"],"Gaia DR3 "+row["source_id"])
        self.assertIsNone(convert(dict(row,parallax_over_error="5")))
        self.assertIsNone(convert(dict(row,parallax="nan")))
        self.assertIn("TOP 50000",query(50000))
        with self.assertRaises(ValueError):query(100001)
