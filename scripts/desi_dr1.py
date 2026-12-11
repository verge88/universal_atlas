"""Build a bounded DESI DR1 spectroscopic galaxy sample through NOIRLab Astro Data Lab TAP.

The query uses the DR1 Main Survey primary galaxy redshifts from the
stellar_mass_emline value-added table. The output is a representative sample,
not the full 14.7-million-row table. Distances are display-only line-of-sight
comoving distances in the explicitly recorded flat-LCDM convention.
"""
import argparse
import csv
import functools
import io
import json
import math
import time
from pathlib import Path
from urllib.parse import urlencode
from urllib.request import Request, urlopen

from scripts.galaxies import C, H0, OM, comoving_mpc

ROOT = Path(__file__).resolve().parents[1]
TAP_URL = "https://datalab.noirlab.edu/tap/sync"
SOURCE_URL = "https://data.desi.lbl.gov/public/dr1/"
TABLE_URL = "https://datalab.noirlab.edu/data-explorer?showTable=desi_dr1.stellar_mass_emline"
LICENSE = "Creative Commons Attribution 4.0 International (CC BY 4.0)"
FIELDS = ("targetid", "target_ra", "target_dec", "z", "zerr", "healpix",
          "survey", "program", "zcat_primary", "random_id")
ACKNOWLEDGMENT = """DESI DR1 data citation and acknowledgment
Data release: DESI Collaboration et al. (2026), “Data Release 1 of the Dark Energy Spectroscopic Instrument”.
License: Creative Commons Attribution 4.0 International (CC BY 4.0).
Data source: https://data.desi.lbl.gov/public/dr1/
Catalog access: NOIRLab Astro Data Lab, desi_dr1.stellar_mass_emline.

Required DESI acknowledgment:
This research used data obtained with the Dark Energy Spectroscopic Instrument (DESI). DESI construction and operations is managed by the Lawrence Berkeley National Laboratory. This material is based upon work supported by the U.S. Department of Energy, Office of Science, Office of High-Energy Physics, under Contract No. DE–AC02–05CH11231, and by the National Energy Research Scientific Computing Center, a DOE Office of Science User Facility under the same contract. Additional support for DESI was provided by the U.S. National Science Foundation (NSF), Division of Astronomical Sciences under Contract No. AST-0950945 to the NSF's National Optical-Infrared Astronomy Research Laboratory; the Science and Technology Facilities Council of the United Kingdom; the Gordon and Betty Moore Foundation; the Heising-Simons Foundation; the French Alternative Energies and Atomic Energy Commission (CEA); the National Council of Humanities, Science and Technology of Mexico (CONAHCYT); the Ministry of Science and Innovation of Spain (MICINN), and by the DESI Member Institutions: www.desi.lbl.gov/collaborating-institutions. The DESI collaboration is honored to be permitted to conduct scientific research on I’oligam Du’ag (Kitt Peak), a mountain with particular significance to the Tohono O’odham Nation. Any opinions, findings, and conclusions or recommendations expressed in this material are those of the author(s) and do not necessarily reflect the views of the National Science Foundation, the U.S. Department of Energy, or any of the listed funding agencies.

This local sample is a subset of the public DR1 catalog. The positions and redshifts are retained; the displayed distances are recomputed using the documented flat-LCDM convention H0=70 km/s/Mpc and Omega_m=0.3.
"""

@functools.lru_cache(maxsize=16384)
def distance_error_mpc(z, zerr):
    if not math.isfinite(z) or not math.isfinite(zerr) or z < 0 or zerr < 0:
        return None
    expansion = math.sqrt(OM * (1.0 + z) ** 3 + 1.0 - OM)
    return C / H0 / expansion * zerr

def query(limit=30000, random_cut=1.0):
    if not 100 <= limit <= 100000:
        raise ValueError("limit must be 100..100000")
    if not math.isfinite(random_cut) or not 0 < random_cut <= 100:
        raise ValueError("random_cut must be in (0,100]")
    return (
        f"SELECT TOP {limit} {', '.join(FIELDS)} "
        "FROM desi_dr1.stellar_mass_emline "
        "WHERE survey = 'main' AND zcat_primary = true "
        "AND z >= 0.005 AND z <= 1.6 "
        f"AND random_id < {random_cut:.8g} "
        "ORDER BY random_id"
    )

def truth(value):
    return str(value or "").strip().lower() in ("true", "t", "1", "yes")

def safe(value):
    return str(value or "").replace("\t", " ").replace("\r", " ").replace("\n", " ").strip()

def parse(data):
    if isinstance(data, str):
        data = data.encode("utf-8")
    lines = data.decode("utf-8-sig").splitlines()
    while lines and (not lines[0].strip() or lines[0].lstrip().startswith("#")):
        lines.pop(0)
    reader = csv.DictReader(io.StringIO("\n".join(lines)))
    if not set(FIELDS).issubset(reader.fieldnames or []):
        preview = " | ".join(lines[:4])[:700]
        raise ValueError("DESI TAP did not return the expected DR1 CSV columns; response preview: " + preview)
    for row in reader:
        try:
            targetid = safe(row["targetid"])
            ra, dec, z = (float(row[k]) for k in ("target_ra", "target_dec", "z"))
            zerr = float(row["zerr"])
            healpix = int(float(row["healpix"]))
            if not targetid.isdigit() or not all(map(math.isfinite, (ra, dec, z, zerr))):
                continue
            if not (0 <= ra < 360 and -90 <= dec <= 90 and 0.005 <= z <= 1.6 and 0 <= zerr <= 0.1):
                continue
            if safe(row["survey"]).lower() != "main" or not truth(row["zcat_primary"]):
                continue
            program = safe(row["program"]).lower()
            if program not in ("bright", "dark", "backup"):
                program = "unknown"
            distance = comoving_mpc(z)
            d_error = distance_error_mpc(z, zerr)
            note = (f"z={z:.10g}; zerr={zerr:.10g}; healpix={healpix}; "
                    f"survey=main; program={program}; redshift_source=Redrock;")
            yield {
                "id": f"DESI DR1 {targetid}",
                "name": f"DESI DR1 {targetid}",
                "kind": "galaxy",
                "ra": ra % 360.0,
                "dec": dec,
                "z": z,
                "z_error": zerr,
                "distance": distance * 1_000_000.0,
                "distance_error_mpc": d_error,
                "source": "DESI DR1 / stellar_mass_emline",
                "distance_type": "comoving_mpc_flat_LCDM",
                "survey": "main",
                "program": program,
                "healpix": healpix,
                "note": note,
            }
        except (ValueError, TypeError, KeyError, OverflowError):
            continue

def download(sql, timeout=90):
    params = urlencode({"REQUEST": "doQuery", "LANG": "ADQL", "FORMAT": "csv", "QUERY": sql})
    req = Request(TAP_URL + "?" + params, headers={"User-Agent": "UniversalAtlas/0.1 (DESI DR1 catalog)"})
    with urlopen(req, timeout=timeout) as response:
        return response.read()

def build(output, limit=30000, random_cut=1.0, credits_output=None, fetcher=download):
    output = Path(output)
    credits_output = Path(credits_output) if credits_output else output.parent / "DESI-DR1-ACKNOWLEDGMENTS.txt"
    credits_output.parent.mkdir(parents=True, exist_ok=True)
    credits_output.write_text(ACKNOWLEDGMENT, encoding="utf-8")
    output.parent.mkdir(parents=True, exist_ok=True)
    attempts = [(limit, random_cut)]
    if limit > 10000:
        attempts.append((10000, min(random_cut, 0.5)))
    if limit > 2000:
        attempts.append((2000, min(random_cut, 0.2)))
    records = []
    used_query = ""
    last_error = None
    for attempt_limit, attempt_cut in attempts:
        sql = query(attempt_limit, attempt_cut)
        try:
            candidate_records = list(parse(fetcher(sql)))
            if len(candidate_records) < min(attempt_limit, 1000):
                raise RuntimeError(f"DESI sample unexpectedly small: {len(candidate_records)}")
            records = candidate_records
            used_query = sql
            break
        except Exception as exc:
            last_error = exc
            records = []
            print(f"DESI DR1 TAP attempt TOP {attempt_limit}, random_id<{attempt_cut} failed: {exc}", flush=True)
            if (attempt_limit, attempt_cut) != attempts[-1]:
                time.sleep(2)
    if not records:
        raise RuntimeError(f"DESI DR1 TAP failed after {len(attempts)} attempts: {last_error}")
    records.sort(key=lambda o: (o["healpix"], int(o["id"].rsplit(" ", 1)[1])))
    payload = {
        "label": "DESI DR1 Main Survey reliable galaxy redshift sample",
        "release": "DESI DR1",
        "source_url": SOURCE_URL,
        "table_url": TABLE_URL,
        "tap_url": TAP_URL,
        "license": LICENSE,
        "citation": "DESI Collaboration et al. (2026), Data Release 1 of the Dark Energy Spectroscopic Instrument",
        "selection": "survey=main; zcat_primary=true; SPECTYPE=GALAXY; ZWARN=0; 0.005<=z<=1.6",
        "sample_method": "random_id threshold followed by a bounded TOP query",
        "query": used_query,
        "returned_sources": len(records),
        "cosmology": {"model": "flat LCDM display convention", "H0_km_s_Mpc": H0,
                      "Omega_m": OM, "Omega_lambda": 1.0 - OM, "c_km_s": C},
        "distance_method": "line-of-sight comoving distance; peculiar velocities not reconstructed",
        "objects": records,
    }
    temporary = output.with_suffix(output.suffix + ".tmp")
    temporary.write_text(json.dumps(payload, ensure_ascii=False, separators=(",", ":"), allow_nan=False), encoding="utf-8")
    temporary.replace(output)
    print(f"DESI DR1: {len(records)} main-survey galaxy redshifts", flush=True)
    return payload

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--limit", type=int, default=30000)
    parser.add_argument("--random-cut", type=float, default=1.0)
    parser.add_argument("--output", type=Path, default=ROOT / "site/desi_dr1.json")
    parser.add_argument("--credits-output", type=Path, default=ROOT / "build/native-data/DESI-DR1-ACKNOWLEDGMENTS.txt")
    args = parser.parse_args()
    build(args.output, args.limit, args.random_cut, args.credits_output)
