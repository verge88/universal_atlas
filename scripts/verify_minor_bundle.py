"""Verify that dwarf-planet surface assets are present in an offline simulator bundle."""
import argparse
import hashlib
import json
import math
from pathlib import Path

REQUIRED_MAPS = ("pluto", "haumea", "eris", "makemake", "ceres")
JPEG_SOF = {0xC0, 0xC1, 0xC2, 0xC3, 0xC5, 0xC6, 0xC7, 0xC9, 0xCA, 0xCB, 0xCD, 0xCE, 0xCF}

def jpeg_dimensions(data: bytes):
    if len(data) < 4 or data[:2] != b"\xff\xd8":
        raise ValueError("not a JPEG stream")
    i = 2
    while i + 4 <= len(data):
        if data[i] != 0xFF:
            i += 1
            continue
        while i < len(data) and data[i] == 0xFF:
            i += 1
        if i >= len(data):
            break
        marker = data[i]
        i += 1
        if marker in (0xD8, 0xD9) or 0xD0 <= marker <= 0xD7:
            continue
        if i + 2 > len(data):
            break
        length = int.from_bytes(data[i:i+2], "big")
        if length < 2 or i + length > len(data):
            raise ValueError("invalid JPEG segment length")
        if marker in JPEG_SOF:
            if length < 7:
                raise ValueError("short JPEG frame header")
            height = int.from_bytes(data[i+3:i+5], "big")
            width = int.from_bytes(data[i+5:i+7], "big")
            return width, height
        i += length
    raise ValueError("JPEG dimensions not found")

def png_dimensions(data: bytes):
    if len(data) < 24 or data[:8] != b"\x89PNG\r\n\x1a\n" or data[12:16] != b"IHDR":
        raise ValueError("not a valid PNG IHDR")
    return int.from_bytes(data[16:20], "big"), int.from_bytes(data[20:24], "big")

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
            width, height = jpeg_dimensions(data)
            if width < 512 or abs(width / height - 2.0) > 0.02:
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
            if (len(header) != 4 or header[0] != "UA-RADIAL-1" or
                    not 1.0 <= float(header[1]) <= 5.0 or
                    int(header[2]) != 512 or int(header[3]) != 256):
                failures.append("Ceres: invalid radial shape header")
            width, height = png_dimensions(shape_png.read_bytes())
            if (width, height) != (512, 256):
                failures.append(f"Ceres: invalid radial shape dimensions ({width}x{height})")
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
