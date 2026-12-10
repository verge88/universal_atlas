"""Original LRO LOLA LDEM_16 V3.1, 16 samples/degree, little endian half-metres."""
import array
import hashlib
import json
from pathlib import Path
import sys
import urllib.request

BASE = "https://pds-geosciences.wustl.edu/lro/lro-l-lola-3-rdr-v1/lrolol_1xxx/data/lola_gdr/cylindrical/img/ldem_16"
SIZE = 5760 * 2880 * 2

def validate(data):
    if len(data) != SIZE:
        raise ValueError(f"Unexpected LOLA byte count {len(data)}")
    a = array.array("h")
    a.frombytes(data)
    if sys.byteorder != "little":
        a.byteswap()
    lo, hi = min(a), max(a)
    if not -20000 <= lo < -10000 or not 18000 < hi <= 24000:
        raise ValueError(f"Unexpected LOLA range {lo}..{hi}")
    return lo, hi

def main():
    dest = Path("build/native-data/elevation")
    dest.mkdir(parents=True, exist_ok=True)
    path = dest / "moon-lola.img"
    if path.exists():
        data = path.read_bytes()
        try:
            validate(data)
        except ValueError:
            path.unlink()
    if not path.exists():
        with urllib.request.urlopen(BASE + ".img", timeout=90) as r:
            data = r.read(SIZE + 1)
        validate(data)
        tmp = path.with_suffix(".tmp")
        tmp.write_bytes(data)
        tmp.replace(path)
    lo, hi = validate(data)
    meta = {"source":BASE+".img","label":BASE+".lbl","credit":"NASA LRO LOLA Science Team / PDS","width":5760,"height":2880,"encoding":"signed int16 little endian","scale_m":0.5,"reference_radius_m":1737400,"min_m":lo/2,"max_m":hi/2,"sha256":hashlib.sha256(data).hexdigest()}
    (dest/"moon-lola.json").write_text(json.dumps(meta,indent=2))
    print(f"LOLA validated: {lo/2}..{hi/2} m")

if __name__ == "__main__":
    main()
