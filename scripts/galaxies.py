"""Fetch a bounded, observed SDSS DR17 spectroscopic galaxy sample."""
import argparse
import concurrent.futures
import csv
import functools
import io
import json
import math
import time
from pathlib import Path
from urllib.parse import urlencode
from urllib.request import Request, urlopen

ROOT = Path(__file__).resolve().parents[1]
TAP_URL = "https://datalab.noirlab.edu/tap/sync"
SKY_URL = "https://skyserver.sdss.org/dr17/SkyServerWS/SearchTools/SqlSearch"
H0, OM, C = 70.0, 0.3, 299792.458

@functools.lru_cache(maxsize=16384)
def comoving_mpc(z):
    if not math.isfinite(z) or not 0 <= z <= 2:
        raise ValueError("redshift out of range")
    n = 128
    h = z / n
    def f(x):
        return 1 / math.sqrt(OM * (1 + x) ** 3 + 1 - OM)
    return C / H0 * h / 3 * (f(0) + f(z) + sum((4 if i % 2 else 2) * f(i * h) for i in range(1, n)))

def query(lo, hi, limit):
    if not (0 <= lo < hi <= 360 and 1 <= limit <= 5000):
        raise ValueError("invalid query bounds")
    return (f"SELECT TOP {limit} specobjid AS sid, ra, dec, z, zerr AS zErr "
            "FROM sdss_dr17.specobj "
            f"WHERE class='GALAXY' AND zwarning=0 AND z BETWEEN 0.005 AND 0.8 "
            f"AND ra >= {lo} AND ra < {hi} ORDER BY specobjid")

def skyserver_query(lo, hi, limit):
    return (f"SELECT TOP {limit} CAST(specObjID AS varchar(32)) AS sid, ra, dec, z, zErr "
            f"FROM SpecObj WHERE class='GALAXY' AND zWarning=0 AND z BETWEEN 0.005 AND 0.8 "
            f"AND ra >= {lo} AND ra < {hi} ORDER BY specObjID")

def parse(data):
    if isinstance(data, str):
        data = data.encode("utf-8")
    lines = data.decode("utf-8-sig").splitlines()
    while lines and (not lines[0].strip() or lines[0].lstrip().startswith("#")):
        lines.pop(0)
    reader = csv.DictReader(io.StringIO("\n".join(lines)))
    names = {name.strip().lower(): name for name in (reader.fieldnames or [])}
    required = {"sid", "ra", "dec", "z", "zerr"}
    if not required.issubset(names):
        raise ValueError("SDSS did not return expected CSV header")
    for row in reader:
        try:
            sid = str(row[names["sid"]]).strip()
            ra, dec, z, err = (float(row[names[k]]) for k in ("ra", "dec", "z", "zerr"))
            if not sid.isdigit() or not all(map(math.isfinite, (ra, dec, z, err))):
                continue
            if not (0 <= ra < 360 and -90 <= dec <= 90 and .005 <= z <= .8 and err >= 0):
                continue
            yield dict(id="SDSS " + sid, name="SDSS " + sid, kind="galaxy", ra=ra, dec=dec,
                       z=z, z_error=err, distance=comoving_mpc(z) * 1e6,
                       source="SDSS DR17 / SpecObj", distance_type="comoving_mpc_flat_LCDM")
        except (ValueError, TypeError, KeyError, AttributeError):
            continue

def download(sql, timeout=45):
    params = urlencode({"REQUEST": "doQuery", "LANG": "ADQL", "FORMAT": "csv", "QUERY": sql})
    req = Request(TAP_URL + "?" + params, headers={"User-Agent": "UniversalAtlas/0.11 (SDSS DR17 catalog)"})
    with urlopen(req, timeout=timeout) as response:
        return response.read()

def download_skyserver(sql, timeout=45):
    req = Request(SKY_URL + "?" + urlencode({"cmd": sql, "format": "csv"}),
                  headers={"User-Agent": "UniversalAtlas/0.11 (SDSS DR17 catalog)"})
    with urlopen(req, timeout=timeout) as response:
        return response.read()

def build(output, per_sector=500, fetcher=download, fallback=download_skyserver):
    objects = {}
    sectors = list(range(0, 360, 60))
    queries = [query(lo, lo + 60, per_sector) for lo in sectors]

    def fetch_sector(lo, sql):
        records = None
        last_error = None
        # Run two bounded Data Lab attempts, then use the independent SkyServer endpoint.
        for attempt in range(2):
            try:
                records = list(parse(fetcher(sql)))
                if records:
                    return lo, records
                last_error = RuntimeError("Data Lab returned an empty SDSS sector")
            except (OSError, ValueError, RuntimeError) as error:
                last_error = error
            if attempt == 0:
                time.sleep(1)
        try:
            records = list(parse(fallback(skyserver_query(lo, lo + 60, per_sector))))
        except Exception as error:
            # One unavailable sky sector must not discard valid spectra from the
            # other sectors. The final minimum below still prevents empty bundles.
            print(f"SDSS sector {lo}: Data Lab and SkyServer unavailable ({last_error}; {error}); continuing", flush=True)
            return lo, []
        return lo, records

    # A small bounded worker pool keeps the six sky sectors from serially consuming
    # the entire release-build timeout when either public service is slow.
    with concurrent.futures.ThreadPoolExecutor(max_workers=3) as pool:
        for lo, records in pool.map(lambda args: fetch_sector(*args), zip(sectors, queries)):
            for obj in records:
                objects[obj["id"]] = obj
            print(f"SDSS sector {lo}: {len(records)} spectra", flush=True)
    if len(objects) < 100:
        raise RuntimeError(f"SDSS sample unexpectedly small: {len(objects)}")
    payload = {"label": "SDSS DR17 spectroscopic sample", "release": "SDSS DR17",
               "source_url": "https://www.sdss.org/dr17/", "access_url": TAP_URL,
               "model": {"H0": H0, "Omega_m": OM, "Omega_lambda": 1 - OM},
               "queries": queries, "objects": list(objects.values())}
    output = Path(output)
    output.parent.mkdir(parents=True, exist_ok=True)
    temp = output.with_suffix(".tmp")
    temp.write_text(json.dumps(payload, separators=(",", ":"), allow_nan=False), encoding="utf-8")
    temp.replace(output)
    print(f"SDSS galaxies: {len(objects)}", flush=True)
    return payload

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=ROOT / "site/galaxies.json")
    parser.add_argument("--per-sector", type=int, default=500)
    args = parser.parse_args()
    build(args.output, args.per_sector)
