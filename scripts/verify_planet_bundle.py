"""Verify the shipped original texture files without network or third-party modules."""
import argparse
import hashlib
import json
from pathlib import Path

SOURCE = Path(__file__).resolve().parents[1] / "native/engine/assets/planet-textures.json"

def verify(root):
    source = json.loads(SOURCE.read_text(encoding="utf-8"))
    manifest = json.loads((root / "manifest.json").read_text(encoding="utf-8"))
    if manifest["license"] != source["license"] or not (root / "CREDITS.txt").is_file():
        raise ValueError("Missing or incorrect texture attribution")
    for tier, path, expected in (
        ("maps", root, source["maps"]),
        ("bundled_ultra", root / "ultra", [x for x in source["maps"] if "ultra_url" in x]),
    ):
        records = {x["file"]: x for x in manifest[tier]}
        for item in expected:
            name = item["file"]
            rec = records[name]
            optional = tier == "bundled_ultra" and item.get("ultra_optional")
            if rec.get("missing"):
                if optional:
                    print(f"{tier}/{name}: optional, using base")
                    continue
                raise ValueError(f"Missing required {tier}/{name}")
            w, h = rec["size"]
            minimum = item.get("ultra_min_width", 8192) if tier == "bundled_ultra" else 1024
            if not minimum <= w <= 8192 or w != 2 * h:
                raise ValueError(f"Invalid dimensions for {tier}/{name}: {w}x{h}")
            with (path / name).open("rb") as stream:
                actual = hashlib.file_digest(stream, "sha256").hexdigest()
            if actual != rec["sha256"]:
                raise ValueError(f"Checksum mismatch: {tier}/{name}")
            print(f"{tier}/{name}: {w}x{h}, SHA-256 OK")
    print("Bundled planet textures verified")

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    verify(parser.parse_args().root)
