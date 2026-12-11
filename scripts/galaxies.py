"""Fetch a bounded, observed SDSS DR17 spectroscopic galaxy sample."""
import argparse
import concurrent.futures
import csv
import functools
import gzip
import http.cookiejar
import io
import json
import math
import time
import xml.etree.ElementTree as ET
from pathlib import Path
from urllib.error import HTTPError, URLError
from urllib.parse import urlencode
from urllib.request import HTTPCookieProcessor, Request, build_opener, urlopen

ROOT = Path(__file__).resolve().parents[1]
TAP_URL = "https://datalab.noirlab.edu/tap/sync"
TAP_ASYNC_URL = "https://datalab.noirlab.edu/tap/async"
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

def download(sql, timeout=30):
    params = urlencode({"REQUEST": "doQuery", "LANG": "ADQL", "FORMAT": "csv", "QUERY": sql})
    req = Request(TAP_URL + "?" + params, headers={"User-Agent": "UniversalAtlas/0.11 (SDSS DR17 catalog)"})
    with urlopen(req, timeout=timeout) as response:
        return response.read()

def download_async(sql, timeout=120):
    """Run a public NOIRLab TAP query asynchronously (UWS), then fetch its CSV result."""
    opener = build_opener(HTTPCookieProcessor(http.cookiejar.CookieJar()))

    def request(url, data=None, method=None, request_timeout=45):
        body = urlencode(data).encode("utf-8") if data is not None else None
        headers = {"User-Agent": "UniversalAtlas/0.11 (SDSS DR17 catalog)"}
        if body is not None:
            headers["Content-Type"] = "application/x-www-form-urlencoded"
        req = Request(url, data=body, method=method, headers=headers)
        return opener.open(req, timeout=request_timeout)

    params = {"REQUEST": "doQuery", "LANG": "ADQL", "FORMAT": "csv",
              "MAXREC": 5000, "QUERY": sql}
    with request(TAP_ASYNC_URL, params) as response:
        body = response.read()
        job_url = response.geturl().rstrip("/")
    prefix = TAP_ASYNC_URL + "/"
    if not job_url.startswith(prefix):
        try:
            root = ET.fromstring(body)
            job_id = root.findtext(".//{*}jobId")
        except ET.ParseError:
            job_id = None
        if not job_id or "/" in job_id:
            raise RuntimeError("NOIRLab TAP async service did not return a UWS job identifier")
        job_url = prefix + job_id

    deadline = time.monotonic() + timeout
    try:
        # NOIRLab's TAP UWS implementation requires an explicit POST to start a job.
        with request(job_url + "/phase", {"PHASE": "RUN"}):
            pass
        while time.monotonic() < deadline:
            with request(job_url + "/phase", request_timeout=30) as response:
                phase = response.read().decode("utf-8", "replace").strip().upper()
            if phase == "COMPLETED":
                with request(job_url + "/results/result", request_timeout=90) as response:
                    data = response.read()
                return gzip.decompress(data) if data.startswith(b"\x1f\x8b") else data
            if phase in ("ERROR", "ABORTED", "UNKNOWN"):
                try:
                    with request(job_url + "/error", request_timeout=20) as response:
                        detail = response.read().decode("utf-8", "replace")[:1000]
                except (HTTPError, URLError, TimeoutError):
                    detail = "no TAP error document"
                raise RuntimeError(f"NOIRLab TAP job ended in {phase}: {detail}")
            if phase == "PENDING":
                with request(job_url + "/phase", {"PHASE": "RUN"}):
                    pass
            time.sleep(3)
        raise TimeoutError(f"NOIRLab TAP async job exceeded {timeout} seconds")
    finally:
        try:
            with request(job_url, method="DELETE", request_timeout=15):
                pass
        except (HTTPError, URLError, TimeoutError):
            pass


def download_skyserver(sql, timeout=60):
    req = Request(SKY_URL + "?" + urlencode({"cmd": sql, "format": "csv"}),
                  headers={"User-Agent": "UniversalAtlas/0.11 (SDSS DR17 catalog)"})
    with urlopen(req, timeout=timeout) as response:
        return response.read()

def build(output, per_sector=2000, fetcher=download_async, fallback=download_skyserver):
    objects = {}
    sectors = list(range(0, 360, 60))
    queries = [query(lo, lo + 60, per_sector) for lo in sectors]
    output = Path(output)
    output.parent.mkdir(parents=True, exist_ok=True)
    completed_sectors = []
    successful_sectors = []

    def save_snapshot():
        payload = {"label": "SDSS DR17 spectroscopic sample", "release": "SDSS DR17",
                   "source_url": "https://www.sdss.org/dr17/", "access_url": TAP_URL,
                   "model": {"H0": H0, "Omega_m": OM, "Omega_lambda": 1 - OM},
                   "queries": queries, "completed_sectors": sorted(completed_sectors),
                   "sectors_with_data": sorted(successful_sectors),
                   "partial": len(successful_sectors) < len(sectors),
                   "objects": list(objects.values())}
        temp = output.with_suffix(".tmp")
        temp.write_text(json.dumps(payload, separators=(",", ":"), allow_nan=False), encoding="utf-8")
        temp.replace(output)
        return payload

    def fetch_sector(lo, sql):
        records = None
        last_error = None
        # SkyServer has returned the quickest public DR17 slices in prior CI runs.
        # Try it first, then NOIRLab's asynchronous TAP and its sync endpoint.
        sources = [
            (fallback, skyserver_query(lo, lo + 60, per_sector), "SDSS SkyServer"),
            (fetcher, sql, "NOIRLab TAP async"),
        ]
        if fetcher is download_async:
            sources.append((download, sql, "NOIRLab TAP sync"))
        for fetch, source_query, source_name in sources:
            try:
                records = list(parse(fetch(source_query)))
                if records:
                    print(f"SDSS sector {lo}: {len(records)} spectra via {source_name}", flush=True)
                    return lo, records
                last_error = RuntimeError(f"{source_name} returned an empty sector")
            except (OSError, ValueError, RuntimeError, HTTPError, URLError, TimeoutError) as error:
                last_error = error
        # One unavailable sky sector must not discard valid spectra from the
        # other sectors. The final minimum below still prevents empty bundles.
        print(f"SDSS sector {lo}: all public endpoints unavailable ({last_error}); continuing", flush=True)
        return lo, []

    # Persist a valid sample as soon as any sector returns. If a later public
    # endpoint stalls, the release can still package the already retrieved DR17 data.
    with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
        futures = {pool.submit(fetch_sector, lo, sql): lo for lo, sql in zip(sectors, queries)}
        for future in concurrent.futures.as_completed(futures):
            lo, records = future.result()
            completed_sectors.append(lo)
            if records:
                successful_sectors.append(lo)
            for obj in records:
                objects[obj["id"]] = obj
            print(f"SDSS sector {lo}: {len(records)} spectra", flush=True)
            if len(objects) >= 100:
                save_snapshot()
    if len(objects) < 100:
        raise RuntimeError(f"SDSS sample unexpectedly small: {len(objects)}")
    payload = save_snapshot()
    print(f"SDSS galaxies: {len(objects)}", flush=True)
    return payload

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=ROOT / "site/galaxies.json")
    parser.add_argument("--per-sector", type=int, default=2000)
    args = parser.parse_args()
    build(args.output, args.per_sector)
