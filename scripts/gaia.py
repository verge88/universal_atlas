"""Bounded Gaia DR3 sample from NOIRLab Astro Data Lab, with ESA TAP fallback."""
import argparse
import gzip
import http.cookiejar
import json
import math
import time
from pathlib import Path
from urllib.error import HTTPError, URLError
from urllib.parse import urlencode
from urllib.request import build_opener, HTTPCookieProcessor, Request, urlopen

from scripts.catalog import rows, record

ROOT = Path(__file__).resolve().parents[1]
DATALAB_TAP = "https://datalab.noirlab.edu/tap/sync"
ESA_TAP = "https://gea.esac.esa.int/tap-server/tap/async"
SOURCE_URL = "https://gea.esac.esa.int/archive/"
DATALAB_TABLE_URL = "https://datalab.noirlab.edu/data-explorer?showTable=gaia_dr3.gaia_source"

def query(limit, table="gaia_dr3.gaia_source", distant=False):
    # Preserve the observed-atlas positional distant flag as well as table selection.
    if isinstance(table, bool):
        distant, table = table, "gaia_dr3.gaia_source"
    parallax_filter = "parallax >= 0.05 AND parallax < 1" if distant else "parallax >= 1"
    if not 1 <= limit <= 100000:
        raise ValueError("limit must be 1..100000")
    if table not in ("gaia_dr3.gaia_source", "gaiadr3.gaia_source"):
        raise ValueError("unsupported Gaia DR3 table")
    return (f"SELECT TOP {limit} source_id,ra,dec,parallax,parallax_over_error,phot_g_mean_mag,bp_rp "
            f"FROM {table} WHERE random_index < 10000000 "
            f"AND {parallax_filter} AND parallax_over_error >= 10 "
            "AND phot_g_mean_mag IS NOT NULL ORDER BY random_index")

def convert(row):
    try:
        parallax = float(row["parallax"])
        snr = float(row["parallax_over_error"])
        magnitude = float(row["phot_g_mean_mag"])
        source_id = str(row["source_id"]).strip()
        if (not source_id.isdigit() or not all(map(math.isfinite, (parallax, snr, magnitude)))
                or parallax < .05 or snr < 10):
            return None
        obj = record("Gaia DR3 " + source_id, "Gaia DR3 " + source_id, "star",
                     row["ra"], row["dec"], 1000 / parallax, "ESA Gaia DR3")
        if obj:
            obj.update(mag=magnitude, parallax_mas=parallax, parallax_snr=snr, epoch=2016.0)
            try:
                color = float(row.get("bp_rp", ""))
                if math.isfinite(color):
                    obj["bp_rp"] = color
            except (ValueError, TypeError):
                pass
        return obj
    except (ValueError, TypeError, KeyError, AttributeError):
        return None

def datalab_csv(adql, limit, timeout=120):
    params = urlencode({"REQUEST": "doQuery", "LANG": "ADQL", "FORMAT": "csv",
                        "MAXREC": limit, "QUERY": adql})
    req = Request(DATALAB_TAP + "?" + params,
                  headers={"User-Agent": "UniversalAtlas/0.11 (Gaia DR3 sample)"})
    with urlopen(req, timeout=timeout) as response:
        return response.read()

def async_csv(adql, limit, timeout=600):
    """Submit an anonymous ESA TAP/UWS job; retained as an independent fallback."""
    opener = build_opener(HTTPCookieProcessor(http.cookiejar.CookieJar()))
    def request(url, data=None, method=None):
        body = urlencode(data).encode() if data is not None else None
        return opener.open(Request(url, data=body, method=method,
                                   headers={"User-Agent": "UniversalAtlas/0.11"}), timeout=60)
    with request(ESA_TAP, dict(REQUEST="doQuery", LANG="ADQL", FORMAT="csv",
                               QUERY=adql, MAXREC=limit, PHASE="RUN")) as response:
        job = response.geturl().rstrip("/")
    if not job.startswith(ESA_TAP + "/") or job == ESA_TAP:
        raise RuntimeError("ESA TAP did not return a job URL")
    print("Gaia ESA job: " + job, flush=True)
    deadline = time.monotonic() + timeout
    try:
        while time.monotonic() < deadline:
            try:
                with request(job + "/phase") as response:
                    phase = response.read().decode().strip().upper()
            except (HTTPError, URLError, TimeoutError) as error:
                if isinstance(error, HTTPError) and error.code not in (408, 429, 500, 502, 503, 504):
                    raise
                time.sleep(10)
                continue
            print("Gaia ESA phase: " + phase, flush=True)
            if phase == "COMPLETED":
                with request(job + "/results/result") as response:
                    data = response.read()
                return gzip.decompress(data) if data.startswith(b"\x1f\x8b") else data
            if phase in ("ERROR", "ABORTED", "UNKNOWN"):
                raise RuntimeError("Gaia ESA job ended in " + phase)
            if phase == "PENDING":
                with request(job + "/phase", {"PHASE": "RUN"}):
                    pass
            time.sleep(10)
        raise TimeoutError("Gaia ESA TAP job timed out")
    finally:
        try:
            with request(job, method="DELETE"):
                pass
        except (HTTPError, URLError, TimeoutError):
            pass

def build(limit, output, fetcher=None, distant=False):
    adql = query(limit, distant=distant)
    sources = ([(fetcher, "injected test source", adql)] if fetcher else
               [(datalab_csv, "NOIRLab Astro Data Lab", adql),
                (async_csv, "ESA Gaia Archive", query(limit, "gaiadr3.gaia_source", distant=distant))])
    objects = {}
    errors = []
    used_source = ""
    for fetch, label, source_query in sources:
        try:
            objects = {}
            for row in rows(fetch(source_query, limit)):
                obj = convert(row)
                if obj and ((obj["parallax_mas"] < 1) == distant):
                    objects[obj["id"]] = obj
            if len(objects) < min(limit, 1000):
                raise RuntimeError(f"Gaia result unexpectedly small: {len(objects)}")
            used_source = label
            break
        except Exception as error:
            errors.append(f"{label}: {error}")
            print(f"Gaia source unavailable ({label}): {error}", flush=True)
    if not used_source:
        raise RuntimeError("Gaia DR3 failed through all sources: " + " | ".join(errors))
    output = Path(output)
    output.parent.mkdir(parents=True, exist_ok=True)
    payload = {"label": "Gaia DR3 quality-filtered sample", "release": "Gaia DR3",
               "source_url": SOURCE_URL, "access_url": DATALAB_TABLE_URL,
               "access_method": used_source, "query": adql, "objects": list(objects.values())}
    output.write_text(json.dumps(payload, ensure_ascii=False, separators=(",", ":"), allow_nan=False),
                      encoding="utf-8")
    print(f"Gaia DR3: {len(objects)} observed sources ({used_source})", flush=True)
    return payload

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--limit", type=int, default=10000)
    parser.add_argument("--distant", action="store_true", help="Sample 1–20 kpc parallaxes")
    parser.add_argument("--output", type=Path, default=ROOT / "build/gaia.json")
    args = parser.parse_args()
    build(args.limit, args.output, distant=args.distant)
