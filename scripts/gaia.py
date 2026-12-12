"""Bounded Gaia DR3 acquisition. Never invent positions or convert IDs to floats."""
import argparse
import json
import math
import gzip
import time
import http.cookiejar
from urllib.request import build_opener, HTTPCookieProcessor, Request
from urllib.error import HTTPError, URLError
from pathlib import Path
from urllib.parse import urlencode
from scripts.catalog import download, rows, record
ROOT = Path(__file__).resolve().parents[1]
TAP = "https://gea.esac.esa.int/tap-server/tap/async"
def query(limit, distant=False):
    if not 1 <= limit <= 100000:
        raise ValueError("limit must be 1..100000")
    parallax_filter = "parallax >= 0.05 AND parallax < 1" if distant else "parallax >= 1"
    random_limit = 30000000 if distant else 10000000
    return (f"SELECT TOP {limit} source_id,ra,dec,parallax,parallax_over_error,phot_g_mean_mag,bp_rp "
            f"FROM gaiadr3.gaia_source WHERE random_index < {random_limit} "
            f"AND {parallax_filter} AND parallax_over_error >= 10 "
            "AND phot_g_mean_mag IS NOT NULL AND in_galaxy_candidates = 'false' "
            "AND in_qso_candidates = 'false' ORDER BY random_index")
def convert(row):
    try:
        p = float(row["parallax"])
        snr = float(row["parallax_over_error"])
        mag = float(row["phot_g_mean_mag"])
        sid = row["source_id"].strip()
        if not sid.isdigit() or not all(map(math.isfinite, (p, snr, mag))) or p < .05 or snr < 10:
            return None
        obj = record("Gaia DR3 "+sid, "Gaia DR3 "+sid, "star", row["ra"], row["dec"], 1000/p, "ESA Gaia DR3")
        if obj:
            obj.update(mag=mag, parallax_mas=p, parallax_snr=snr, epoch=2016.0)
            try:
                color = float(row.get("bp_rp",""))
                if math.isfinite(color):
                    obj["bp_rp"] = color
            except (ValueError, TypeError):
                pass
        return obj
    except (ValueError, TypeError, KeyError, AttributeError):
        return None
def async_csv(adql, limit, timeout=600):
    """Submit an anonymous TAP/UWS job; poll the phase instead of holding a sync connection."""
    opener = build_opener(HTTPCookieProcessor(http.cookiejar.CookieJar()))
    def request(url, data=None, method=None):
        body = urlencode(data).encode() if data is not None else None
        return opener.open(Request(url, data=body, method=method, headers={"User-Agent":"UniversalAtlas/0.5"}), timeout=60)
    with request(TAP, dict(REQUEST="doQuery", LANG="ADQL", FORMAT="csv", QUERY=adql, MAXREC=limit, PHASE="RUN")) as r:
        job = r.geturl().rstrip("/")
    if not job.startswith(TAP+"/") or job == TAP:
        raise RuntimeError("TAP did not return a job URL")
    print("Gaia job: "+job, flush=True)
    deadline=time.monotonic()+timeout
    try:
        while time.monotonic()<deadline:
            try:
                with request(job+"/phase") as r:
                    phase=r.read().decode().strip().upper()
            except (HTTPError, URLError, TimeoutError) as e:
                if isinstance(e, HTTPError) and e.code not in (408,429,500,502,503,504):
                    raise
                time.sleep(10)
                continue
            print("Gaia phase: "+phase, flush=True)
            if phase=="COMPLETED":
                with request(job+"/results/result") as r:
                    data=r.read()
                return gzip.decompress(data) if data.startswith(b"\x1f\x8b") else data
            if phase in ("ERROR","ABORTED","UNKNOWN"):
                raise RuntimeError("Gaia job ended in "+phase)
            if phase=="PENDING":
                with request(job+"/phase", {"PHASE":"RUN"}): pass
            time.sleep(10)
        raise TimeoutError("Gaia TAP job timed out")
    finally:
        try:
            with request(job, method="DELETE"): pass
        except (HTTPError, URLError, TimeoutError): pass

def build(limit, output, distant=False):
    adql = query(limit,distant)
    objects = {}
    for row in rows(async_csv(adql, limit)):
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
    p.add_argument("--distant", action="store_true", help="Sample high-S/N Gaia parallaxes from 1 to 20 kpc")
    args = p.parse_args()
    build(args.limit, args.output,args.distant)
