"""Convert Universal Atlas catalogs into OpenSpace point-cloud assets."""
import argparse
import csv
import json
import math
import shutil
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GROUPS = {"star": "stars", "planet": "exoplanets", "galaxy": "galaxies"}

def position(ra, dec, distance, frame="ecliptic"):
    """Right-handed equatorial Cartesian pc, optionally rotate to J2000 ecliptic."""
    if not all(math.isfinite(v) for v in (ra, dec, distance)):
        raise ValueError("Non-finite coordinate")
    if not (0 <= ra <= 360 and -90 <= dec <= 90 and distance >= 0):
        raise ValueError("Coordinate out of range")
    a, d = math.radians(ra), math.radians(dec)
    x = distance * math.cos(d) * math.cos(a)
    y = distance * math.cos(d) * math.sin(a)
    z = distance * math.sin(d)
    if frame == "equatorial":
        return x, y, z
    if frame != "ecliptic":
        raise ValueError("Unknown frame")
    e = math.radians(23.439291111)
    return x, y * math.cos(e) + z * math.sin(e), -y * math.sin(e) + z * math.cos(e)

def export(catalog, output, frame="ecliptic"):
    data = json.loads(Path(catalog).read_text(encoding="utf-8"))
    output = Path(output)
    output.mkdir(parents=True, exist_ok=True)
    records = {kind: [] for kind in GROUPS}
    for obj in data["objects"]:
        kind = obj["kind"]
        if kind not in GROUPS:
            raise ValueError("Unknown object type: " + kind)
        if obj["distance"] == 0:  # Existing OpenSpace Sun, not a cloud point
            continue
        coords = position(obj["ra"], obj["dec"], obj["distance"], frame)
        records[kind].append((*coords, obj["distance"], obj["name"]))
    counts = {}
    for kind, filename in GROUPS.items():
        with (output / (filename + ".csv")).open("w", newline="", encoding="utf-8") as f:
            writer = csv.writer(f)
            writer.writerow(["x", "y", "z", "distance_pc", "name"])
            writer.writerows(records[kind])
        counts[kind] = len(records[kind])
    shutil.copyfile(ROOT / "native/openspace/universal_atlas.asset", output / "universal_atlas.asset")
    shutil.copyfile(ROOT / "native/openspace/README.md", output / "README.md")
    manifest = {"frame": frame, "origin": "Sun", "unit": "pc", "counts": counts,
                "catalog_label": data["label"], "planet_positions": "host system",
                "sources": ["HYG v4.1 (CC BY-SA 4.0), https://github.com/astronexus/HYG-Database",
                            "NASA Exoplanet Archive PSCompPars",
                            "Curated approximate galaxies (SIMBAD/NED)"]}
    (output / "manifest.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    print(json.dumps(manifest))
    return counts

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--catalog", type=Path, default=ROOT / "site/catalog.json")
    p.add_argument("--output", type=Path, default=ROOT / "build/universal_atlas")
    p.add_argument("--frame", choices=["ecliptic", "equatorial"], default="ecliptic")
    args = p.parse_args()
    export(args.catalog, args.output, args.frame)
