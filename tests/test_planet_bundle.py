import hashlib
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
from scripts import verify_planet_bundle

class PlanetBundle(unittest.TestCase):
    def test_required_and_optional_layers(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "ultra").mkdir()
            (root / "CREDITS.txt").write_text("CC BY 4.0")
            maps = [{"file":"earth.jpg", "ultra_url":"earth8k"},
                    {"file":"sun.jpg", "ultra_url":"sun4k",
                     "ultra_min_width":4096,"ultra_optional":True}]
            source = root / "source.json"
            source.write_text(json.dumps({"license":"CC BY 4.0","maps":maps}))
            def record(path, width):
                data = str(path).encode()
                path.write_bytes(data)
                return {"file":path.name,"size":[width,width//2],
                        "sha256":hashlib.sha256(data).hexdigest()}
            manifest = {
                "license":"CC BY 4.0",
                "maps":[record(root / m["file"],2048) for m in maps],
                "bundled_ultra":[record(root / "ultra" / "earth.jpg",8192),
                                 {"file":"sun.jpg","missing":True}],
            }
            def save():
                (root / "manifest.json").write_text(json.dumps(manifest))
            save()
            with patch.object(verify_planet_bundle,"SOURCE",source):
                verify_planet_bundle.verify(root)
                (root / "ultra" / "earth.jpg").write_bytes(b"corrupted")
                with self.assertRaisesRegex(ValueError,"Checksum mismatch"):
                    verify_planet_bundle.verify(root)
                manifest["bundled_ultra"][0]["size"]=[4096,2048]
                save()
                with self.assertRaisesRegex(ValueError,"Invalid dimensions"):
                    verify_planet_bundle.verify(root)
                manifest["bundled_ultra"][0]["missing"]=True
                save()
                with self.assertRaisesRegex(ValueError,"Missing required"):
                    verify_planet_bundle.verify(root)

if __name__ == "__main__":
    unittest.main()
