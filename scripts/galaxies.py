"""Fetch bounded spectroscopic SDSS DR17 sample, with explicit flat LCDM distances."""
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
ROOT = Path(__file__).resolve().parents[1]
URL = "https://skyserver.sdss.org/dr17/SkyServerWS/SearchTools/SqlSearch"
H0, OM, C = 70.0, 0.3, 299792.458
@functools.lru_cache(maxsize=16384)
def comoving_mpc(z):
    if not math.isfinite(z) or not 0 <= z <= 2:
        raise ValueError("redshift out of range")
    n=128
    h=z/n
    def f(x): return 1/math.sqrt(OM*(1+x)**3+1-OM)
    return C/H0*h/3*(f(0)+f(z)+sum((4 if i%2 else 2)*f(i*h) for i in range(1,n)))
def query(lo, hi, limit):
    if not (0 <= lo < hi <= 360 and 1 <= limit <= 5000):
        raise ValueError("invalid query bounds")
    return (f"SELECT TOP {limit} CAST(specObjID AS varchar(32)) AS sid, ra, dec, z, zErr "
            f"FROM SpecObj WHERE class='GALAXY' AND zWarning=0 AND z BETWEEN 0.005 AND 0.8 "
            f"AND ra >= {lo} AND ra < {hi} ORDER BY specObjID")
def parse(data):
    lines=data.decode("utf-8-sig").splitlines()
    while lines and (not lines[0].strip() or lines[0].startswith("#")): lines.pop(0)
    reader=csv.DictReader(io.StringIO("\n".join(lines)))
    if not {"sid","ra","dec","z","zErr"}.issubset(reader.fieldnames or []):
        raise ValueError("SDSS did not return expected CSV header")
    for row in reader:
        try:
            sid=row["sid"].strip()
            ra,dec,z,err=map(float,(row["ra"],row["dec"],row["z"],row["zErr"]))
            if not sid.isdigit() or not all(map(math.isfinite,(ra,dec,z,err))): continue
            if not (0<=ra<360 and -90<=dec<=90 and .005<=z<=.8 and err>=0): continue
            yield dict(id="SDSS "+sid,name="SDSS "+sid,kind="galaxy",ra=ra,dec=dec,
                       z=z,z_error=err,distance=comoving_mpc(z)*1e6,source="SDSS DR17 / SpecObj",
                       distance_type="comoving_mpc_flat_LCDM")
        except (ValueError,TypeError,KeyError,AttributeError): continue
def download(sql):
    req=Request(URL+"?"+urlencode({"cmd":sql,"format":"csv"}),headers={"User-Agent":"UniversalAtlas/0.7"})
    with urlopen(req,timeout=45) as r: return r.read()
def build(output, per_sector=2000):
    objects={}; queries=[]
    for lo in range(0,360,60):
        sql=query(lo,lo+60,per_sector)
        queries.append(sql)
        for attempt in range(2):
            try:
                records=list(parse(download(sql)))
                if not records: raise RuntimeError("empty SDSS sector")
                break
            except (OSError,ValueError,RuntimeError):
                if attempt: raise
                time.sleep(3)
        for o in records: objects[o["id"]]=o
        print(f"SDSS sector {lo}: {len(records)} spectra",flush=True)
    if len(objects)<100: raise RuntimeError("SDSS sample unexpectedly small")
    payload={"label":"SDSS DR17 spectroscopic sample","model":{"H0":H0,"Omega_m":OM,"Omega_lambda":1-OM},
             "queries":queries,"objects":list(objects.values())}
    output=Path(output); output.parent.mkdir(parents=True,exist_ok=True)
    temp=output.with_suffix(".tmp")
    temp.write_text(json.dumps(payload,separators=(",",":"),allow_nan=False),encoding="utf-8")
    temp.replace(output)
    print(f"SDSS galaxies: {len(objects)}")
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--output",type=Path,default=ROOT/"site/galaxies.json")
    p.add_argument("--per-sector",type=int,default=2000)
    args=p.parse_args()
    build(args.output,args.per_sector)
