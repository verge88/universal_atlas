"""Download observed catalog data; fail rather than silently fabricate records."""
import csv, gzip, io, json, math, pathlib, urllib.request, urllib.parse
ROOT = pathlib.Path(__file__).resolve().parents[1]
HYG = "https://raw.githubusercontent.com/astronexus/HYG-Database/main/hyg/CURRENT/hygdata_v41.csv"
NASA = "https://exoplanetarchive.ipac.caltech.edu/TAP/sync"
def download(url):
    req = urllib.request.Request(url, headers={"User-Agent":"UniversalAtlas/0.1"})
    with urllib.request.urlopen(req, timeout=180) as response:
        data = response.read()
    return gzip.decompress(data) if data.startswith(b"\x1f\x8b") else data
def rows(data):
    return csv.DictReader(io.StringIO(data.decode("utf-8-sig")))
def record(id, name, kind, ra, dec, distance, source):
    try:
        ra, dec, distance = map(float, (ra, dec, distance))
    except (ValueError, TypeError):
        return None
    if not all(map(math.isfinite, (ra, dec, distance))) or not (0 <= ra <= 360 and -90 <= dec <= 90 and distance > 0):
        return None
    return dict(id=id, name=name, kind=kind, ra=round(ra%360,6), dec=round(dec,6), distance=round(distance,6), source=source)
def build():
    seed=json.loads((ROOT/"site/seed.json").read_text())
    stars=[]
    try:
        data=download(HYG)
    except urllib.error.HTTPError as error:
        if error.code != 404: raise
        data=download(HYG+".gz")
    for row in rows(data):
        try: ra=float(row["ra"])*15
        except (ValueError, TypeError): continue
        item=record("HYG "+row["id"], row.get("proper") or ("HIP "+row["hip"] if row.get("hip") else "HYG "+row["id"]), "star", ra,row["dec"],row["dist"],"HYG v4.1 / Astronexus")
        if item and item["distance"]<100000:
            stars.append(item)
    query="select pl_name,hostname,ra,dec,sy_dist,pl_rade,pl_bmasse from pscomppars where sy_dist is not null and ra is not null and dec is not null"
    planets=[]
    for row in rows(download(NASA+"?"+urllib.parse.urlencode({"query":query,"format":"csv"}))):
        item=record("NASA "+row["pl_name"],row["pl_name"],"planet",row["ra"],row["dec"],row["sy_dist"],"NASA Exoplanet Archive PSCompPars")
        if item:
            item["note"]="Host: "+row["hostname"]+"; radius (Earth): "+(row["pl_rade"] or "unknown")+"; mass (Earth): "+(row["pl_bmasse"] or "unknown")+"; marker at host position"
            planets.append(item)
    assert len(stars)>10000 and len(planets)>1000, "Catalog unexpectedly small"
    objects=[o for o in seed["objects"] if o["kind"]=="galaxy" or o["id"]=="Sun"]+stars+planets
    target=ROOT/"site/catalog.json"
    target.write_text(json.dumps({"label":"HYG v4.1 + NASA + curated galaxies","objects":objects},ensure_ascii=False,separators=(",",":"),allow_nan=False),encoding="utf-8")
    print(f"Generated {len(objects)} records ({len(stars)} stars, {len(planets)} planets)")
if __name__=="__main__":
    build()
