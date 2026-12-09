"""Fetch the original NASA MOLA MEGDR numeric elevation grid, not a shaded image."""
import argparse
import array
import hashlib
import json
from pathlib import Path
import sys
import urllib.request

BASE = "https://pds-geosciences.wustl.edu/mgs/mgs-m-mola-5-megdr-l3-v1/mgsl_300x/meg016/megt90n000eb"
SIZE = 5760 * 2880 * 2

def validate(data):
    if len(data) != SIZE:
        raise ValueError(f"Incorrect DEM size {len(data)}")
    a = array.array("h")
    a.frombytes(data)
    if sys.byteorder == "little":
        a.byteswap()
    lo, hi = min(a), max(a)
    if not -12000 <= lo < -1000 or not 10000 < hi <= 25000:
        raise ValueError(f"Unexpected elevation range {lo}..{hi}")
    return lo, hi

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", type=Path, default=Path("build/native-data/elevation"))
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    path = args.out / "mars-mola.img"
    if path.exists():
        data = path.read_bytes()
        try:
            validate(data)
        except ValueError:
            path.unlink()
    if not path.exists():
        req = urllib.request.Request(BASE + ".img", headers={"User-Agent": "UniversalAtlas/0.9.6"})
        with urllib.request.urlopen(req, timeout=90) as r:
            data = r.read(SIZE + 1)
        validate(data)
        tmp = path.with_suffix(".tmp")
        tmp.write_bytes(data)
        tmp.replace(path)
    lo, hi = validate(data)
    manifest = {"source": BASE + ".img", "label": BASE + ".lbl", "credit": "NASA MGS MOLA Science Team / PDS Geosciences Node", "width": 5760, "height": 2880, "unit": "metre above areoid", "encoding": "signed int16 big endian", "sha256": hashlib.sha256(data).hexdigest(), "min": lo, "max": hi}
    (args.out / "manifest.json").write_text(json.dumps(manifest, indent=2))
    print(f"MOLA validated: {lo}..{hi} m")

if __name__ == "__main__":
    main()
