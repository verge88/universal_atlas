import hashlib
import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from recover_minor_assets import recover, valid, records

# Minimal JPEG SOF stream sufficient for the bundle dimension verifier.
JPEG = bytes.fromhex("ffd8ffc0000b080100020001011100ffd9")

class RecoverMinorTests(unittest.TestCase):
    def test_preserve_fresh_and_recover_with_provenance(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            old, new = root / "old" / "minor-textures", root / "new" / "minor-textures"
            old.mkdir(parents=True)
            new.mkdir(parents=True)
            rec = lambda name, data: dict(name=name, sha256=hashlib.sha256(data).hexdigest(), credit="fixture", kind="illustrative")
            for name in ("haumea", "eris", "makemake"):
                (old / f"{name}.jpg").write_bytes(JPEG)
            (old / "manifest.json").write_text(json.dumps([rec("haumea", JPEG), rec("eris", JPEG), rec("makemake", b"bad")]))
            fresh = JPEG + b"fresh"
            (new / "eris.jpg").write_bytes(fresh)
            (new / "manifest.json").write_text(json.dumps([rec("eris", fresh), dict(name="haumea", missing=True)]))
            recover(root / "old", root / "new")
            r = records(new)
            self.assertTrue(valid(new, "haumea", r["haumea"]))
            self.assertEqual(r["haumea"]["kind"], "illustrative")
            self.assertIn("recovered_from", r["haumea"])
            self.assertEqual((new / "eris.jpg").read_bytes(), fresh)
            self.assertFalse((new / "makemake.jpg").exists())

if __name__ == "__main__":
    unittest.main()
