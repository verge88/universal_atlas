"""Acquire independent observed catalog layers via CDS TAP with per-source caches."""
import argparse
import concurrent.futures
import csv
import gzip
import zipfile
import re
import io
import json
import math
import pathlib
import urllib.parse
import urllib.request
import urllib.error

from scripts.catalog import record, ROOT
from scripts.galaxies import H0, OM, C, download as sdss_download, query as sdss_query

VIZIER = "https://tapvizier1.cds.unistra.fr/TAPVizieR/tap/sync"
SIMBAD = "https://simbad.cfa.harvard.edu/simbad/sim-tap/sync"
SIMBAD_MIRROR = "https://simbad.cds.unistra.fr/simbad/sim-tap/sync"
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
    try:
        response = urllib.request.urlopen(req, timeout=45)
    except urllib.error.HTTPError as error:
        detail = error.read(2048).decode("utf-8", errors="replace")
        raise RuntimeError(f"TAP HTTP {error.code}: {detail}") from error
    with response:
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
    unit={"pc":1,"kpc":1000,"Mpc":1e6,"ly":1/3.261563777}.get(row.get("dist_unit",row.get("unit")))
    dist=positive(row.get("dist"))
    if not kind or not unit or not dist or not row.get("main_id"):
        return None
    name=row["main_id"]
    o=record("SIMBAD "+name,name,kind,row.get("ra"),row.get("dec"),dist*unit,"SIMBAD / "+row.get("bibcode",""))
    if o:
        o["note"]="Published distance; SIMBAD type "+row["otype"]
    return o

def fetch_vizier(source):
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
        query = ("SELECT TOP 20000 b.main_id,b.ra,b.dec,b.otype,d.dist,d.unit AS dist_unit,d.bibcode AS bibcode "
                 "FROM basic AS b JOIN mesDistance AS d ON b.oid=d.oidref "
                 "WHERE b.otype IN ('PN','HII','SNR','GNe','RNe','DNe','MoC','BH','GlC','OpC') "
                 "AND d.dist > 0 ORDER BY bibcode DESC")
        try:
            rows=tap(SIMBAD,query,20000)
        except (OSError,ValueError,RuntimeError) as error:
            print(f"SIMBAD primary failed: {error}",flush=True)
            rows=tap(SIMBAD_MIRROR,query,20000)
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

# Published archives and pinned survey mirrors are independent of live TAP availability.
def public_bytes(url,timeout=65):
    req=urllib.request.Request(url,headers={"User-Agent":"UniversalAtlas/0.12"})
    with urllib.request.urlopen(req,timeout=timeout) as response:
        return response.read()

def nanograv_galaxies():
    url="https://raw.githubusercontent.com/nanograv/nanograv_galaxy_catalog_2MRS/75fde1a9378ac072a6e49eb6c43f686d01d2c767/Galaxy_properties_test.txt"
    for row in public_bytes(url).decode("ascii").splitlines():
        parts=row.split()
        if len(parts)<2:
            continue
        ident=parts[0]
        match=re.fullmatch(r"(\d{2})(\d{2})(\d{4})([+-])(\d{2})(\d{2})(\d{3})",ident)
        dist=positive(parts[1])
        if not match or not dist:
            continue
        h,m,s,sign,dd,dm,ds=match.groups()
        ra=15*(int(h)+int(m)/60+int(s)/100/3600)
        dec=(int(dd)+int(dm)/60+int(ds)/10/3600)*(-1 if sign=="-" else 1)
        o=record("2MASS "+ident,"2MASS J"+ident,"galaxy",ra,dec,dist*1e6,
                 "NANOGrav 2MRS / Arzoumanian et al. 2021")
        if o:
            o["distance_type"]="published distance estimate, Mpc"
            yield o

def lambert_groups():
    url="https://raw.githubusercontent.com/TrystanScottLambert/2MRS_GroupCatalog_Dash/b9ebb79b3f7c1c75bd4bf4738dbbcff5df0af8de/Table1.csv"
    for row in csv.DictReader(io.StringIO(public_bytes(url).decode("utf-8-sig"))):
        dist=positive(row.get("Co_Moving_Distance"))
        if not dist or not row.get("Group_ID"):
            continue
        name="2MRS Group "+row["Group_ID"]
        common=row.get("Other Names","").strip()
        o=record(name,common if common not in ("","-") else name,"galaxy_cluster",row.get("Ra"),row.get("Dec"),dist*1e6,
                 "2MRS galaxy groups / Lambert et al. 2020")
        if o:
            o["distance_type"]="catalogue comoving distance (Mpc)"
            size=positive(row.get("R200"))
            if size:
                o["extent_pc"]=size*1e6
            o["note"]="Galaxy group or cluster; catalogued members: "+row.get("Nmem","unknown")
            yield o

def ucc_clusters():
    url="https://raw.githubusercontent.com/ucc23/ucc/20ce90ee94799012718d602493f5c3270f0ae0c3/assets/clusters_26061511.csv.gz"
    for row in csv.DictReader(io.StringIO(gzip.decompress(public_bytes(url)).decode("utf-8-sig"))):
        dist=positive(row.get("dist"))
        if row.get("bad_oc")!="n":
            continue
        if dist:
            dist*=1000
        else:
            dist=positive(row.get("dist_plx_pc"))
        name=row.get("Name","").strip()
        if not name or not dist:
            continue
        o=record("UCC "+name,name,"cluster",row.get("RA_ICRS"),row.get("DE_ICRS"),dist,
                 "Unified Cluster Catalogue / Perren et al. 2023")
        if o:
            o["distance_type"]="UCC cluster distance estimate"
            yield o

def mirrored_pulsars():
    url="https://raw.githubusercontent.com/SevenSpheres/atnf-pulsars/8060344a83a39099dcd032c4295905fdb0be58e4/atnf_pulsars.csv"
    reader=csv.reader(io.StringIO(public_bytes(url).decode("utf-8-sig")))
    header=next(reader)
    if not all(k in header for k in ("PSRJ","RAJD","DECJD","DIST")):
        raise ValueError("Unexpected ATNF export schema")
    for row in reader:
        if len(row)<len(header):
            continue
        data={alias:row[header.index(k)].strip() for alias,k in
              (("name","PSRJ"),("ra","RAJD"),("dec","DECJD"),("period","P0"),("distance","DIST"))}
        o=pulsar_record(data)
        if o:
            yield o

def milliquas_archive():
    data=public_bytes("https://quasars.org/milliquas.zip",timeout=120)
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        member=next((n for n in archive.namelist() if n.lower().endswith("milliquas.txt")),None)
        if member is None:
            raise ValueError("Missing Milliquas catalogue")
        with archive.open(member) as lines:
            for i,line in enumerate(lines):
                line=line.decode("ascii",errors="replace")
                if len(line)<96 or line[51:55].strip()[:1] not in ("Q","A","B","K","N"):
                    continue
                # Keep all sources with z>=3 and a deterministic 1-in-5 sample
                # of the lower-redshift rows, retaining all sky sectors.
                z=positive(line[76:82].strip())
                if not z or (z<3 and i%5):
                    continue
                o=cosmological_record(dict(name=line[25:50].strip(),ra=line[:11],dec=line[12:23],z=str(z)),
                                      "quasar","Milliquas v8 / Flesch 2023")
                if o:
                    yield o

def sdss_quasars():
    for lo in range(0,360,60):
        sql=sdss_query(lo,lo+60,5000).replace("class='GALAXY'","class='QSO'").replace("0.005 AND 0.8","0.005 AND 7.5")
        data=sdss_download(sql).decode("utf-8-sig")
        lines=[l for l in data.splitlines() if l.strip() and not l.startswith("#")]
        for row in csv.DictReader(lines):
            if not row.get("sid","").isdigit():
                continue
            o=cosmological_record(dict(name="SDSS "+row["sid"],ra=row.get("ra"),dec=row.get("dec"),z=row.get("z")),
                                  "quasar","SDSS DR17 quasars / SpecObj")
            if o:
                yield o

def sexagesimal(value,hours=False):
    sign=-1 if value.startswith("-") else 1
    a,b,c=map(float,value.lstrip("+-").split(":"))
    return sign*(a+b/60+c/3600)*(15 if hours else 1)

def open_ngc():
    # Expansion distances in kpc from Frew, Parker & Bojicic 2016, Table 6.
    # Only finite estimates, no lower limits. Coordinates and angular sizes
    # come from the independently maintained OpenNGC catalogue.
    pn={"IC0418":1.3,"IC2448":2.2,"NGC2392":1.3,"NGC3132":1.2,"NGC3242":.78,
        "NGC3918":1.45,"NGC5882":1.72,"NGC5979":2.0,"NGC6210":2.1,"NGC6302":1.17,
        "NGC6543":1.55,"NGC6572":2.0,"NGC6578":2.90,"NGC6720":.72,"NGC6826":2.1,
        "NGC6881":1.6,"NGC6884":3.30,"NGC6891":2.9,"NGC7009":1.45,"NGC7027":.92,"NGC7662":1.19}
    url="https://raw.githubusercontent.com/mattiaverga/OpenNGC/be3cd6c5498806a2fbb2f7e0452ef802dbb02be0/database_files/NGC.csv"
    for row in csv.DictReader(io.StringIO(public_bytes(url).decode("utf-8-sig")),delimiter=";"):
        name=row.get("Name","")
        try:
            ra,dec=sexagesimal(row["RA"],True),sexagesimal(row["Dec"])
        except (ValueError,KeyError,AttributeError):
            continue
        if name in pn:
            ident="M57" if name=="NGC6720" else name
            o=record(ident,row.get("Common names") or name,"nebula",ra,dec,pn[name]*1000,
                     "OpenNGC (CC BY-SA 4.0) / Frew et al. 2016")
            if o:
                o["distance_type"]="published expansion distance (Table 6)"
        elif row.get("Type")=="G" and positive(row.get("Redshift")) and float(row["Redshift"])>=.005:
            o=cosmological_record(dict(name=name,ra=ra,dec=dec,z=row["Redshift"]),"galaxy",
                                  "OpenNGC (CC BY-SA 4.0) / NED/SDSS")
            if o:
                o["id"]=name
                o["name"]=row.get("Common names") or name
                aliases=[]
                for token in row.get("Identifiers","").split(","):
                    token=token.strip()
                    match=re.fullmatch(r"2MASX J([0-9]{8}[+-][0-9]{7})",token)
                    if match:
                        aliases.append("2MASS "+match.group(1))
                    if token.startswith("PGC ") and token[4:].isdigit():
                        aliases.append("PGC "+str(int(token[4:])))
                o["aliases"]=aliases
        else:
            continue
        if o:
            angular=positive(row.get("MajAx"))
            if angular and angular<120:
                o["extent_pc"]=o["distance"]*math.tan(math.radians(angular/120))
            yield o

def athyg_stars():
    # AT-HYG v3.2 magnitude-11 and nearby-star subset. Preserve the HYG
    # cross-reference so existing named stars are not duplicated in that layer.
    url="https://raw.githubusercontent.com/astronexus/ATHYG-Database/650346e2bc57f664eb411bc5f44ffd94b8006af2/data/subsets/athyg_32_reduced_m11.csv.gz"
    compressed=public_bytes(url,timeout=180)
    with gzip.GzipFile(fileobj=io.BytesIO(compressed)) as stream:
        reader=csv.DictReader(io.TextIOWrapper(stream,encoding="utf-8-sig"))
        for row in reader:
            dist=positive(row.get("dist"))
            if not dist or dist>=100000 or not row.get("id"):
                continue
            try:
                ra=float(row["ra"])*15
            except (KeyError,ValueError,TypeError):
                continue
            ident="AT-HYG "+row["id"]
            name=row.get("proper") or ("HIP "+row["hip"] if row.get("hip") else "TYC "+row["tyc"] if row.get("tyc") else ident)
            o=record(ident,name,"star",ra,row.get("dec"),dist,"AT-HYG v3.2 / Astronexus (CC BY-SA 4.0)")
            if not o:
                continue
            if row.get("hyg","").isdigit():
                o["aliases"]=["HYG "+row["hyg"]]
            o["distance_type"]="AT-HYG estimate; source "+row.get("dist_src","unknown")
            for column,field,low,high,scale in (("mag","mag",-30,40,1),("absmag","absolute_magnitude",-30,40,1),
                                               ("ci","color_index",-.5,3,.85 if row.get("mag_src")=="T" else 1)):
                try:
                    v=float(row.get(column,""))*scale
                    if math.isfinite(v) and low<=v<=high:
                        o[field]=v
                except (TypeError,ValueError):
                    pass
            if row.get("mag_src")=="T":
                o["note"]="Tycho VT photometry; color approximate from BT-VT"
            yield o

def fetch(source):
    alternatives={
        "hecate":[lambda:fetch_vizier(source),nanograv_galaxies],
        "galaxy_clusters":[lambda:fetch_vizier(source),lambert_groups],
        "star_clusters":[ucc_clusters,lambda:fetch_vizier(source)],
        "pulsars":[mirrored_pulsars,lambda:fetch_vizier(source)],
        "quasars":[milliquas_archive,sdss_quasars,lambda:fetch_vizier(source)],
        "simbad":[lambda:fetch_vizier(source)],
        "open_ngc":[open_ngc],
        "athyg":[athyg_stars]
    }
    errors=[]
    for acquire in alternatives[source]:
        try:
            items={o["id"]:o for o in acquire()}
            if len(items)<MINIMUM[source]:
                raise ValueError(f"Only {len(items)} valid records")
            return list(items.values())
        except (OSError,ValueError,RuntimeError,KeyError,zipfile.BadZipFile) as error:
            errors.append(str(error))
            print(f"{source}: source attempt failed: {error}",flush=True)
    raise RuntimeError("; ".join(errors))

MINIMUM={"hecate":1000,"galaxy_clusters":100,"quasars":1000,"star_clusters":100,"pulsars":100,"simbad":10,"open_ngc":20,"athyg":100000}

def update(source, directory, reuse=False):
    path=directory/(source+".json")
    try:
        if reuse and path.exists():
            objects=json.loads(path.read_text(encoding="utf-8"))["objects"]
            if len(objects)>=MINIMUM[source]:
                return f"{source}: {len(objects)} cached | {objects[0]['source']}"
    except (OSError,ValueError,KeyError,TypeError):
        pass
    try:
        objects=fetch(source)
        temp=path.with_suffix(".tmp")
        temp.write_text(json.dumps({"objects":objects},ensure_ascii=False,allow_nan=False,separators=(",",":")),encoding="utf-8")
        temp.replace(path)
        return f"{source}: {len(objects)} fresh | {objects[0]['source']}"
    except (OSError,ValueError,RuntimeError,KeyError) as error:
        return f"{source}: {'cached' if path.exists() else 'unavailable'} ({error})"

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--directory",type=pathlib.Path,default=ROOT/"build/universe")
    parser.add_argument("--source",choices=MINIMUM,action="append")
    parser.add_argument("--reuse",action="store_true",help="Reuse valid independent cached catalog layers")
    args=parser.parse_args()
    args.directory.mkdir(parents=True,exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
        results=[]
        futures=[pool.submit(update,s,args.directory,args.reuse) for s in (args.source or MINIMUM)]
        for future in concurrent.futures.as_completed(futures):
            result=future.result();results.append(result);print(result,flush=True)
    (args.directory/"status.txt").write_text(" | ".join(r.split(" (")[0] for r in results),encoding="utf-8")

if __name__=="__main__":
    main()
