"""Bounded Gaia DR3 acquisition. Never invent positions or convert IDs to floats."""
import argparse
import json
import math
from pathlib import Path
from urllib.parse import urlencode
from scripts.catalog import download, rows, record
ROOT = Path(__file__).resolve().parents[1]
TAP = "https://gea.esac.esa.int/tap-server/tap/sync"
def query(limit):
    if not 1 <= limit <= 100000:
        raise ValueError("limit must be 1..100000")
    return (f"SELECT TOP {limit} source_id,ra,dec,parallax,parallax_over_error,phot_g_mean_mag,bp_rp "
            "FROM gaiadr3.gaia_source WHERE random_index < 10000000 "
            "AND parallax >= 1 AND parallax_over_error >= 10 "
            "AND phot_g_mean_mag IS NOT NULL AND in_galaxy_candidates = 'false' "
            "AND in_qso_candidates = 'false' ORDER BY random_index")
def convert(row):
    try:
        p = float(row["parallax"])
        snr = float(row["parallax_over_error"])
        mag = float(row["phot_g_mean_mag"])
        sid = row["source_id"].strip()
        if not sid.isdigit() or not all(map(math.isfinite, (p, snr, mag))) or p < 1 or snr < 10:
            return None
        obj = record("Gaia DR3 "+sid, "Gaia DR3 "+sid, "star", row["ra"], row["dec"], 1000/p, "ESA Gaia DR3")
        if obj:
            obj.update(mag=mag, parallax_mas=p, parallax_snr=snr, epoch=2016.0)
            try:
                color = float(row["bp_rp"])
                if math.isfinite(color):
                    obj["bp_rp"] = color
            except (ValueError, TypeError):
                pass
        return obj
    except (ValueError, TypeError, KeyError, AttributeError):
        return None
def build(limit, output):
    adql = query(limit)
    params = urlencode(dict(REQUEST="doQuery", LANG="ADQL", FORMAT="csv", QUERY=adql))
    objects = {}
    for row in rows(download(TAP+"?"+params)):
        obj = convert(row)
        if obj:
            objects[obj["id"]] = obj
    if len(objects) < min(limit, 1000):
        raise RuntimeError(f"Gaia result unexpectedly small: {len(objects)}")
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps({"label":"Gaia DR3 quality-filtered sample", "query":adql,
        "source_url":TAP, "objects":list(objects.values())}, ensure_ascii=False, allow_nan=False), encoding="utf-8")
    print(f"Gaia DR3: {len(objects)} observed sources")
if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--limit", type=int, default=50000)
    p.add_argument("--output", type=Path, default=ROOT/"build/gaia.json")
    args = p.parse_args()
    build(args.limit, args.output)
