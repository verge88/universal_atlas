"""Fail a native release build unless every required survey sample is bundled."""
import argparse
import csv
import json
import math
from collections import Counter
from pathlib import Path

MINIMUMS = {
    "HYG v4.1 / Astronexus": 10_000,
    "NASA Exoplanet Archive PSCompPars": 1_000,
    "DESI DR1 / stellar_mass_emline": 100,
    "SDSS DR17 / SpecObjAll": 100,
}
GAIA_MINIMUM = 1_000

def verify(catalog: Path, out_dir: Path | None = None):
    if not catalog.is_file():
        raise FileNotFoundError(f"Missing native catalog: {catalog}")
    counts = Counter()
    kinds = Counter()
    ids = set()
    rows = 0
    with catalog.open("r", encoding="utf-8", newline="") as stream:
        version_header = stream.readline().rstrip("\r\n").split("\t")
        expected = ["UA-CATALOG-1", "id", "name", "kind", "ra_deg", "dec_deg", "distance_pc", "source", "note"]
        if version_header != expected:
            raise ValueError("Native catalog header or format version is invalid")
        reader = csv.DictReader(stream, delimiter="\t", fieldnames=expected[1:])
        for row in reader:
            ident = row["id"]
            if not ident or ident in ids:
                raise ValueError(f"Empty or duplicate catalog ID: {ident!r}")
            ids.add(ident)
            ra, dec, distance = (float(row[key]) for key in ("ra_deg", "dec_deg", "distance_pc"))
            if not all(map(math.isfinite, (ra, dec, distance))) or not (0 <= ra <= 360 and -90 <= dec <= 90 and distance >= 0):
                raise ValueError(f"Invalid coordinate or distance for {ident}")
            counts[row["source"]] += 1
            kinds[row["kind"]] += 1
            rows += 1
    failures = []
    for source, minimum in MINIMUMS.items():
        if counts[source] < minimum:
            failures.append(f"{source}: {counts[source]} rows; need at least {minimum}")
    gaia = sum(value for source, value in counts.items() if source.startswith("ESA Gaia DR"))
    if gaia < GAIA_MINIMUM:
        failures.append(f"Gaia DR3/DR4: {gaia} rows; need at least {GAIA_MINIMUM}")
    if failures:
        raise RuntimeError("Native release is missing required prebundled survey data:\n- " + "\n- ".join(failures))
    gaia_release = "Gaia DR4" if counts["ESA Gaia DR4"] else "Gaia DR3"
    status = (
        f"HYG/NASA bundled ({counts['HYG v4.1 / Astronexus']} stars, "
        f"{counts['NASA Exoplanet Archive PSCompPars']} exoplanets) | "
        f"DESI DR1 bundled ({counts['DESI DR1 / stellar_mass_emline']} galaxies) | "
        f"SDSS DR17 bundled ({counts['SDSS DR17 / SpecObjAll']} galaxies) | "
        f"{gaia_release} bundled ({gaia} stars)"
    )
    manifest = {
        "format": "UA-NATIVE-CATALOG-MANIFEST-1",
        "total_records": rows,
        "kind_counts": dict(sorted(kinds.items())),
        "source_counts": dict(sorted(counts.items())),
        "required_sources": list(MINIMUMS) + ["ESA Gaia DR3 or ESA Gaia DR4"],
        "runtime_network_required": False,
    }
    destination = out_dir or catalog.parent
    destination.mkdir(parents=True, exist_ok=True)
    (destination / "catalog-status.txt").write_text(status + "\n", encoding="utf-8")
    (destination / "catalog-manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(status)
    print(f"Verified {rows} native records; no runtime catalog downloads required.")
    return manifest

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("catalog", type=Path)
    parser.add_argument("--out-dir", type=Path)
    args = parser.parse_args()
    verify(args.catalog, args.out_dir)
