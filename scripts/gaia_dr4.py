"""Fetch a reproducible, quality-filtered Gaia DR4 3-D star sample via ESA TAP.

This is a representative local-geometry sample, not the complete 2.8-billion-row
catalogue. The complete catalogue can be converted from sorted TAP CSV shards
with import_gaia_dr4.py. Distances use inverse parallax only at S/N >= 10.
"""
import argparse
import csv
import io
import json
import math
from pathlib import Path
from scripts.gaia import async_csv

ROOT = Path(__file__).resolve().parents[1]
TAP = "https://gea.esac.esa.int/tap-server/tap/async"
SOURCE_URL = "https://gea.esac.esa.int/archive/"
FIELDS = ("source_id","designation","ref_epoch","ra","dec","parallax","parallax_error",
          "parallax_over_error","phot_g_mean_mag","bp_rp","pmra","pmdec","radial_velocity",
          "astrometry_origin","unreliable_astrometry","random_index")

def finite(value):
    try:
        result=float(value)
        return result if math.isfinite(result) else None
    except (TypeError,ValueError):
        return None

def query(limit,random_window=10_000_000):
    if not 1<=limit<=500_000: raise ValueError("limit must be 1..500000")
    if not limit<=random_window<=2_800_000_000: raise ValueError("random_window must be between limit and 2.8 billion")
    return (f"SELECT TOP {limit} {', '.join(FIELDS)} FROM gaiadr4.gaia_source "
            f"WHERE random_index < {random_window} AND parallax >= 1 "
            "AND parallax_over_error >= 10 AND phot_g_mean_mag IS NOT NULL "
            "ORDER BY random_index")

def convert(row):
    sid=str(row.get("source_id","")).strip()
    designation=str(row.get("designation","")).strip() or "Gaia DR4 "+sid
    ra,dec=finite(row.get("ra")),finite(row.get("dec"))
    parallax,error=finite(row.get("parallax")),finite(row.get("parallax_error"))
    magnitude=finite(row.get("phot_g_mean_mag"))
    epoch=finite(row.get("ref_epoch"))
    if epoch is None: epoch=2017.5
    if (not sid.isdigit() or not designation.startswith("Gaia DR4 ") or
        not designation[9:].isdigit() or ra is None or dec is None or
        parallax is None or error is None or magnitude is None or error<=0 or
        parallax<=0 or parallax/error<10 or not 0<=ra<=360 or
        not -90<=dec<=90 or not 1900<=epoch<=2200):
        return None
    distance=1000.0/parallax
    if not math.isfinite(distance) or not 0<distance<=100_000: return None
    obj={"id":designation,"name":designation,"kind":"star","ra":ra%360.0,"dec":dec,
         "distance":distance,"source":"ESA Gaia DR4","epoch_jyear":epoch,
         "parallax_mas":parallax,"parallax_error_mas":error,
         "parallax_snr":parallax/error,"mag":magnitude}
    for source,target in (("bp_rp","bp_rp"),("pmra","pmra_masyr"),
                          ("pmdec","pmdec_masyr"),("radial_velocity","radial_velocity_kms")):
        value=finite(row.get(source))
        if value is not None: obj[target]=value
    origin=str(row.get("astrometry_origin","") or "").strip()
    if origin: obj["astrometry_origin"]=origin
    unreliable=str(row.get("unreliable_astrometry","") or "").strip().lower()
    if unreliable in ("true","false"): obj["unreliable_astrometry"]=unreliable=="true"
    return obj

def tap_fetch(adql,limit):
    # Short per-attempt timeout leaves room for progressively smaller TAP queries.
    return async_csv(adql,limit,timeout=180)

def build(limit,output,csv_output=None,random_window=10_000_000,fetcher=None):
    fetcher=fetcher or tap_fetch
    attempts=[(limit,random_window)]
    if limit>5_000: attempts.append((5_000,min(random_window,5_000_000)))
    if limit>1_000: attempts.append((1_000,min(random_window,1_000_000)))
    rows=[];adql="";used_limit=0
    last_error=None
    for candidate_limit,candidate_window in attempts:
        adql=query(candidate_limit,candidate_window)
        try:
            data=fetcher(adql,candidate_limit)
            if isinstance(data,str): data=data.encode("utf-8")
            reader=csv.DictReader(io.StringIO(data.decode("utf-8-sig")))
            candidate_rows=[]
            for row in reader:
                obj=convert(row)
                if obj: candidate_rows.append((int(row["source_id"]),obj,{k:row.get(k,"") for k in FIELDS}))
            if len(candidate_rows)<min(candidate_limit,1_000):
                raise RuntimeError(f"Gaia DR4 result unexpectedly small: {len(candidate_rows)}")
            rows=candidate_rows;used_limit=candidate_limit
            break
        except Exception as exc:
            last_error=exc
            print(f"Gaia DR4 TAP attempt TOP {candidate_limit}, random_index<{candidate_window} failed: {exc}",flush=True)
    if not rows:
        raise RuntimeError(f"Gaia DR4 TAP failed after {len(attempts)} attempts: {last_error}")
    # source_id encodes nested HEALPix; adjacent page chunks are spatially coherent.
    rows.sort(key=lambda item:item[0])
    payload={"label":"Gaia DR4 high-S/N parallax sample","release":"Gaia DR4",
             "source_url":SOURCE_URL,"query":adql,"requested_limit":limit,"returned_limit":used_limit,
             "distance_method":"inverse parallax; parallax/error >= 10; parallax >= 1 mas; distance <= 100 kpc",
             "reference_epoch_jyear":2017.5,"objects":[item[1] for item in rows]}
    output=Path(output);output.parent.mkdir(parents=True,exist_ok=True)
    temp=output.with_suffix(output.suffix+".tmp")
    temp.write_text(json.dumps(payload,ensure_ascii=False,separators=(",",":"),allow_nan=False),encoding="utf-8")
    temp.replace(output)
    if csv_output:
        csv_output=Path(csv_output);csv_output.parent.mkdir(parents=True,exist_ok=True)
        tmp=csv_output.with_suffix(csv_output.suffix+".tmp")
        with tmp.open("w",encoding="utf-8",newline="") as stream:
            writer=csv.DictWriter(stream,fieldnames=FIELDS,extrasaction="ignore");writer.writeheader()
            for _,_,row in rows: writer.writerow(row)
        tmp.replace(csv_output)
    print(f"Gaia DR4: {len(rows)} high-S/N 3-D sources; epoch J2017.5",flush=True)
    return payload

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--limit",type=int,default=50_000)
    p.add_argument("--random-window",type=int,default=10_000_000)
    p.add_argument("--output",type=Path,default=ROOT/"build/gaia-dr4.json")
    p.add_argument("--csv",type=Path,default=ROOT/"build/gaia-dr4.csv")
    a=p.parse_args()
    build(a.limit,a.output,a.csv,a.random_window)
