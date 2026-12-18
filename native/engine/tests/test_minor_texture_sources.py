import hashlib
import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch
import sys
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "scripts"))
import fetch_minor_textures as maps


class ObservedMapTest(unittest.TestCase):
    def test_preview_fallback_and_cache_validation(self):
        with tempfile.TemporaryDirectory() as temp, patch.object(maps, "ROOT", Path(temp)):
            name = "vesta"
            source = maps.OBSERVED[name]
            preview = maps.OBSERVED_PREVIEWS[name]
            # Use the smaller published observation first, then the original.
            with patch.object(maps, "fetch_observed_url", side_effect=[None, {"name": name}]) as fetch:
                self.assertEqual(maps.fetch_observed((name, source)), {"name": name})
                self.assertEqual([x.args[1] for x in fetch.call_args_list], [preview, source[0]])

            path = Path(temp) / "vesta.jpg"
            Image.new("RGB", (512, 256), (121, 104, 84)).save(path)
            record = dict(name=name, url=preview, credit=source[1], source_sha256="fixture-source",
                          size=[512, 256], sha256=hashlib.sha256(path.read_bytes()).hexdigest())
            manifest = Path(temp) / "manifest.json"
            manifest.write_text(json.dumps([record]), encoding="utf-8")
            with patch.object(maps, "fetch_observed_url", side_effect=AssertionError("network not needed")):
                self.assertEqual(maps.fetch_observed((name, source)), record)
            path.write_bytes(b"corrupt")
            self.assertIsNone(maps.cached_map(name, [preview], observed=True))


if __name__ == "__main__":
    unittest.main()
