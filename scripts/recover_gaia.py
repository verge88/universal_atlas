"""Recover only real Gaia DR3 rows from a previously verified native catalog."""
import argparse
import csv
import json
import math
import re
from pathlib import Path
from scripts.export_native import HEADER

def recover(catalog, near, distant, provenance, minimum=1000):
    targets = {False: Path(near), True: Path(distant)}
    wanted = {k for k, p in targets.items() if not p.is_file()}
    if not wanted:
        return {}
    found = {k: {} for k in wanted}
    with Path(catalog).open(encoding="utf-8", newline="") as stream:
        if stream.readline().rstrip("\r\n") != HEADER.rstrip("\n"):
            raise ValueError("Invalid cached native catalog header")
        for row in csv.reader(stream, delimiter="\t"):
            if len(row) != 8:
                raise ValueError("Invalid cached native catalog row")
            ident, name, kind, ra, dec, dist, source, note = row
            if source != "ESA Gaia DR3" or kind != "star" or not re.fullmatch(r"Gaia DR3 [0-9]+", ident):
                continue
            ra, dec, dist = map(float, (ra, dec, dist))
            if not all(map(math.isfinite, (ra, dec, dist))) or not (0 <= ra <= 360 and -90 <= dec <= 90 and 0 < dist <= 20000):
                raise ValueError("Invalid cached Gaia coordinates")
            band = dist > 1000
            if band not in wanted:
                continue
            # The prior pipeline only exported high-S/N parallaxes; verify
            # the original measurement and quality note rather than infer either.
            match = re.search(r"Parallax: ([0-9.eE+-]+) mas; S/N: ([0-9.eE+-]+);", note)
            if not match:
                continue
            parallax, snr = map(float, match.groups())
            if not (math.isfinite(parallax) and math.isfinite(snr) and parallax >= .05 and snr >= 10 and math.isclose(dist, 1000/parallax, rel_tol=1e-6, abs_tol=1e-6)):
                continue
            if ident in found[band]:
                raise ValueError("Duplicate cached Gaia ID: " + ident)
            found[band][ident] = dict(id=ident, name=name, kind=kind, ra=ra, dec=dec, distance=dist,
                source=source, note=note + " Cached from " + provenance + ";", epoch_jyear=2016.0)
    counts = {}
    for band, records in found.items():
        if len(records) < minimum:
            print(f"Cached Gaia {'distant' if band else 'near'} unavailable: {len(records)} valid rows", flush=True)
            continue
        target = targets[band]
        target.parent.mkdir(parents=True, exist_ok=True)
        tmp = target.with_suffix(".tmp")
        tmp.write_text(json.dumps({"release":"Gaia DR3","access_method":"previous verified artifact",
            "source_url":provenance,"objects":list(records.values())}, allow_nan=False, separators=(",",":")), encoding="utf-8")
        tmp.replace(target)
        counts["distant" if band else "near"] = len(records)
    print("Gaia recovery from " + provenance + ": " + str(counts), flush=True)
    return counts

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("catalog", type=Path)
    p.add_argument("--near", type=Path, default=Path("build/gaia.json"))
    p.add_argument("--distant", type=Path, default=Path("build/universe/gaia-distant.json"))
    p.add_argument("--provenance", required=True)
    a = p.parse_args()
    recover(a.catalog, a.near, a.distant, a.provenance)
