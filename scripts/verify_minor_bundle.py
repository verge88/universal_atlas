"""Verify that dwarf-planet surface assets are present in an offline simulator bundle."""
import argparse
import hashlib
import json
from pathlib import Path
from PIL import Image

REQUIRED_MAPS = ("pluto", "haumea", "eris", "makemake", "ceres")

def verify(textures: Path, shapes: Path):
    manifest_path = textures / "manifest.json"
    if not manifest_path.is_file():
        raise FileNotFoundError(f"Missing dwarf texture manifest: {manifest_path}")
    records = {row.get("name"): row for row in json.loads(manifest_path.read_text(encoding="utf-8"))}
    failures = []
    for name in REQUIRED_MAPS:
        path = textures / f"{name}.jpg"
        record = records.get(name)
        if not path.is_file() or not record or record.get("missing"):
            failures.append(f"{name}: required local map is missing")
            continue
        data = path.read_bytes()
        if record.get("sha256") and hashlib.sha256(data).hexdigest() != record["sha256"]:
            failures.append(f"{name}: SHA-256 does not match manifest")
            continue
        try:
            with Image.open(path) as image:
                image.verify()
            with Image.open(path) as image:
                width, height = image.size
                if image.format != "JPEG" or width < 512 or abs(width / height - 2.0) > 0.02:
                    failures.append(f"{name}: invalid equirectangular JPEG ({width}x{height})")
        except Exception as exc:
            failures.append(f"{name}: image validation failed: {exc}")
    # Ceres is the only dwarf planet with an archived PDS shape model in this bundle.
    shape_png, shape_header = shapes / "1.png", shapes / "1.txt"
    if not shape_png.is_file() or not shape_header.is_file():
        failures.append("Ceres: observed radial shape payload is missing")
    else:
        try:
            header = shape_header.read_text(encoding="ascii").split()
            if len(header) != 4 or header[0] != "UA-RADIAL-1" or int(header[2]) != 512 or int(header[3]) != 256:
                failures.append("Ceres: invalid radial shape header")
            with Image.open(shape_png) as image:
                image.verify()
            with Image.open(shape_png) as image:
                if image.format != "PNG" or image.size != (512, 256):
                    failures.append("Ceres: invalid radial shape dimensions")
        except Exception as exc:
            failures.append(f"Ceres: shape validation failed: {exc}")
    if failures:
        raise RuntimeError("Offline dwarf-planet bundle incomplete:\n- " + "\n- ".join(failures))
    print("Offline dwarf-planet assets validated: " + ", ".join(REQUIRED_MAPS) + "; Ceres observed shape")
    return True

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("textures", type=Path)
    parser.add_argument("shapes", type=Path)
    args = parser.parse_args()
    verify(args.textures, args.shapes)
