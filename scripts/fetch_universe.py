"""Acquire independent observed catalog layers via CDS TAP with per-source caches."""
import argparse
import concurrent.futures
import csv
import io
import json
import math
import pathlib
import urllib.parse
import urllib.request
import urllib.error

from scripts.catalog import record, ROOT
from scripts.galaxies import H0, OM, C

VIZIER = "https://tapvizier.cds.unistra.fr/TAPVizieR/tap/sync"
SIMBAD = "https://simbad.cds.unistra.fr/simbad/sim-tap/sync"
# Comoving radial distances: integrate in log(1+z) for a uniform high-z grid.
STEP = math.log1p(20) / 8192
def integrand(u):
    return math.exp(u) / math.sqrt(OM * math.exp(3*u) + 1-OM)
DISTANCE = [0.0]
for i in range(8192):
    DISTANCE.append(DISTANCE[-1] + C/H0 * STEP/6 *
                    (integrand(i*STEP) + 4*integrand((i+.5)*STEP) + integrand((i+1)*STEP)))

def redshift_pc(z):
    z = float(z)
    if not math.isfinite(z) or not 0 < z <= 20:
        raise ValueError("Invalid redshift")
    i = math.log1p(z)/STEP
    lo = min(int(i), 8191)
    return (DISTANCE[lo] + (i-lo)*(DISTANCE[lo+1]-DISTANCE[lo]))*1e6

def tap(endpoint, query, limit):
    body = urllib.parse.urlencode(dict(REQUEST="doQuery", LANG="ADQL", FORMAT="csv",
                                      QUERY=query, MAXREC=limit)).encode()
    req = urllib.request.Request(endpoint, data=body, headers={"User-Agent":"UniversalAtlas/0.12"})
    with urllib.request.urlopen(req, timeout=100) as response:
        reader = csv.DictReader(io.StringIO(response.read().decode("utf-8-sig")))
        if not reader.fieldnames or not any(k.lower() in ("name","column_name","main_id") for k in reader.fieldnames):
            raise ValueError("Unexpected TAP CSV response")
        return [{k.lower():v.strip() if v else "" for k,v in row.items() if k is not None} for row in reader]

def quote(name):
    return '"' + name.replace('"','""') + '"'

# Use TAP metadata to resolve column spelling across catalogue releases. Columns
# used as distances have known units; no fallback from unrelated quantities.
def vizier_rows(table, fields, limit, condition=None, order=None):
    schema = tap(VIZIER, "SELECT column_name FROM TAP_SCHEMA.columns WHERE table_name = '" + table + "' OR table_name = '" + quote(table) + "'", 1000)
    available = {r["column_name"].lower():r["column_name"] for r in schema}
    chosen = {}
    selections = []
    for alias, (names, required) in fields.items():
        actual = next((available[n.lower()] for n in names if n.lower() in available), None)
        if actual:
            chosen[alias] = quote(actual)
            selections.append(quote(actual)+" AS "+quote(alias))
        elif required:
            raise ValueError(f"{table}: missing column for {alias}; available: {list(available)}")
    query = f"SELECT TOP {limit} "+", ".join(selections)+" FROM "+quote(table)
    if condition:
        query += " WHERE "+condition.format(**chosen)
    if order:
        query += " ORDER BY "+order.format(**chosen)
    return tap(VIZIER, query, limit)

def field(*names, required=True):
    return (names, required)

def positive(value):
    try:
        n=float(value)
        if math.isfinite(n) and n>0:
            return n
    except (ValueError, TypeError):
        pass
    return None

def galaxy_record(row):
    dist=positive(row.get("distance"))
    if not dist or not row.get("name"):
        return None
    name="PGC "+row["name"]
    o=record(name, row.get("common") or name, "galaxy", row.get("ra"),row.get("dec"),dist*1e6,
             "HECATE / Kovlakas et al. 2021")
    if o:
        o["distance_type"]="HECATE estimated distance (Mpc)"
        if row.get("sdss","").isdigit() and int(row["sdss"])>0:
            o["aliases"]=["SDSS "+row["sdss"]]
        angle=positive(row.get("size"))
        if angle and angle<120:
            o["extent_pc"]=dist*1e6*math.tan(math.radians(angle/60))
        try:
            morph=float(row.get("morph",""))
            if math.isfinite(morph) and -6<=morph<=11:
                o["morphology"]=morph
        except ValueError:
            pass
    return o

def cosmological_record(row,kind,source):
    if not row.get("name"):
        return None
    try:
        dist=redshift_pc(row.get("z"))
    except (ValueError,TypeError):
        return None
    name=row["name"]
    o=record(source.split(" / ")[0]+" "+name,name,kind,row.get("ra"),row.get("dec"),dist,source)
    if o:
        o["distance_type"]="comoving, flat LCDM H0=70 Omega_m=0.3; z="+row["z"]
    return o

def cluster_record(row):
    p,err=positive(row.get("parallax")),positive(row.get("error"))
    if not p or not err or p/err<10 or not row.get("name"):
        return None
    dist=1000/p
    o=record("Cluster "+row["name"],row["name"],"cluster",row.get("ra"),row.get("dec"),dist,
             "Cavallo et al. 2024 / Hunt & Reffert cluster census")
    if o:
        o["distance_type"]="inverse mean parallax, S/N >= 10"
        angle=positive(row.get("size"))
        if angle and angle<30:
            o["extent_pc"]=dist*math.tan(math.radians(angle))
    return o

def pulsar_record(row):
    dist=positive(row.get("distance"))
    if not dist or not row.get("name"):
        return None
    name=row["name"]
    o=record("PSR "+name,"PSR "+name,"pulsar",row.get("ra"),row.get("dec"),dist*1000,"ATNF Pulsar Catalogue / Manchester et al.")
    if o:
        o["note"]="Catalogue distance estimate; period (s): "+(row.get("period") or "unknown")
    return o

def simbad_record(row):
    kinds={"PN":"nebula","HII":"nebula","SNR":"nebula","GNe":"nebula","RNe":"nebula",
           "DNe":"nebula","MoC":"nebula","BH":"black_hole","GlC":"cluster","OpC":"cluster"}
    kind=kinds.get(row.get("otype"))
    unit={"pc":1,"kpc":1000,"Mpc":1e6,"ly":1/3.261563777}.get(row.get("unit"))
    dist=positive(row.get("dist"))
    if not kind or not unit or not dist or not row.get("main_id"):
        return None
    name=row["main_id"]
    o=record("SIMBAD "+name,name,kind,row.get("ra"),row.get("dec"),dist*unit,"SIMBAD / "+row.get("bibcode",""))
    if o:
        o["note"]="Published distance; SIMBAD type "+row["otype"]
    return o

def fetch(source):
    coords=dict(ra=field("RAJ2000","RA_ICRS","RA2000","RA"),dec=field("DEJ2000","DE_ICRS","DE2000","DEC"))
    if source=="hecate":
        rows=vizier_rows("J/MNRAS/506/1896/hecate",dict(coords,name=field("PGC"),common=field("Name","ObjName","objname",required=False),
            distance=field("Dist","D","Dmean"),size=field("MajAxis","r1",required=False),morph=field("T","Type",required=False),sdss=field("SDSSspecID","sdss_specid",required=False)),210000)
        convert=galaxy_record
    elif source=="galaxy_clusters":
        rows=vizier_rows("J/A+A/688/A187/mcxcii",dict(coords,name=field("MCXC"),z=field("z")),3000)
        convert=lambda r:cosmological_record(r,"galaxy_cluster","MCXC-II / Sadibekova et al. 2024")
    elif source=="quasars":
        rows=vizier_rows("VII/294/catalog",dict(coords,name=field("Name"),z=field("z"),classification=field("Type")),
                         150000,condition="{z} > 0 AND {z} <= 20 AND {classification} LIKE 'Q%'",order="{z} DESC")
        convert=lambda r:cosmological_record(r,"quasar","Milliquas v8 / Flesch 2023") if r.get("classification","").startswith("Q") else None
    elif source=="star_clusters":
        # Independent reanalysis of Hunt & Reffert cross-matched cluster list.
        rows=vizier_rows("J/AJ/167/12/catalog",dict(coords,name=field("Cluster"),parallax=field("plx"),error=field("e_plx")),20000)
        convert=cluster_record
    elif source=="pulsars":
        rows=vizier_rows("B/psr/psr",dict(name=field("PSRJ"),ra=field("RA2000"),dec=field("DE2000"),
                         distance=field("Dist"),period=field("P0",required=False)),5000)
        convert=pulsar_record
    elif source=="simbad":
        rows=tap(SIMBAD,"SELECT TOP 20000 b.main_id,b.ra,b.dec,b.otype,d.dist,d.unit,d.bibcode "
                 "FROM basic AS b JOIN mesDistance AS d ON b.oid=d.oidref "
                 "WHERE b.otype IN ('PN','HII','SNR','GNe','RNe','DNe','MoC','BH','GlC','OpC') "
                 "AND d.dist > 0 ORDER BY d.bibcode DESC",20000)
        convert=simbad_record
    else:
        raise ValueError(source)
    objects={}
    for row in rows:
        o=convert(row)
        if o:
            objects.setdefault(o["id"],o)
    if len(objects)<MINIMUM[source]:
        raise ValueError(f"{source}: unexpectedly small result ({len(objects)})")
    return list(objects.values())

MINIMUM={"hecate":1000,"galaxy_clusters":100,"quasars":1000,"star_clusters":100,"pulsars":100,"simbad":10}

def update(source, directory):
    path=directory/(source+".json")
    try:
        objects=fetch(source)
        temp=path.with_suffix(".tmp")
        temp.write_text(json.dumps({"objects":objects},ensure_ascii=False,allow_nan=False,separators=(",",":")),encoding="utf-8")
        temp.replace(path)
        return f"{source}: {len(objects)} fresh"
    except (OSError,ValueError,RuntimeError,KeyError) as error:
        return f"{source}: {'cached' if path.exists() else 'unavailable'} ({error})"

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--directory",type=pathlib.Path,default=ROOT/"build/universe")
    parser.add_argument("--source",choices=MINIMUM,action="append")
    args=parser.parse_args()
    args.directory.mkdir(parents=True,exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
        results=list(pool.map(lambda s:update(s,args.directory),args.source or MINIMUM))
    for result in results:
        print(result,flush=True)
    (args.directory/"status.txt").write_text(" | ".join(r.split(" (")[0] for r in results),encoding="utf-8")

if __name__=="__main__":
    main()
