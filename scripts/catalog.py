"""Download observed catalog data; fail rather than silently fabricate records."""
import csv, gzip, io, json, math, pathlib, urllib.request, urllib.parse, urllib.error, time
ROOT = pathlib.Path(__file__).resolve().parents[1]
HYG = "https://raw.githubusercontent.com/astronexus/HYG-Database/main/hyg/CURRENT/hygdata_v41.csv"
NASA = "https://exoplanetarchive.ipac.caltech.edu/TAP/sync"
def download(url):
    req = urllib.request.Request(url, headers={"User-Agent":"UniversalAtlas/0.1"})
    for attempt in range(3):
        try:
            with urllib.request.urlopen(req, timeout=90) as response:
                data = response.read()
            break
        except (urllib.error.URLError, TimeoutError) as error:
            if isinstance(error, urllib.error.HTTPError) and error.code not in (408, 429, 500, 502, 503, 504): raise
            if attempt == 2: raise
            print(f'Catalog source retry {attempt+1}: {error}', flush=True)
            time.sleep(2**attempt)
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
            for source, field, lo, hi in (("lum","luminosity_solar",0,1e8),("ci","color_index",-.5,3),("mag","mag",-30,40),("absmag","absolute_magnitude",-30,40)):
                try:
                    value=float(row.get(source,""))
                    if math.isfinite(value) and lo<=value<=hi:
                        item[field]=value
                except (ValueError,TypeError):
                    pass
            stars.append(item)
    query="select pl_name,hostname,ra,dec,sy_dist,pl_rade,pl_bmasse,pl_orbsmax,pl_orbper,pl_orbeccen,pl_orbincl,st_rad,st_teff from pscomppars where sy_dist is not null and ra is not null and dec is not null"
    planets=[]
    for row in rows(download(NASA+"?"+urllib.parse.urlencode({"query":query,"format":"csv"}))):
        item=record("NASA "+row["pl_name"],row["pl_name"],"planet",row["ra"],row["dec"],row["sy_dist"],"NASA Exoplanet Archive PSCompPars")
        if item:
            item["note"]="Host: "+row["hostname"]+"; radius (Earth): "+(row["pl_rade"] or "unknown")+"; mass (Earth): "+(row["pl_bmasse"] or "unknown")+"; a (AU): "+(row["pl_orbsmax"] or "unknown")+"; period (days): "+(row["pl_orbper"] or "unknown")+"; eccentricity: "+(row["pl_orbeccen"] or "unknown")+"; inclination (deg): "+(row["pl_orbincl"] or "unknown")+"; marker at host position"
            for source,field,scale,lo,hi in (
                ("pl_rade","planet_radius_km",6371.,0,1e7),("pl_orbsmax","orbit_au",1.,0,1e5),
                ("pl_orbper","period_days",1.,0,1e9),("pl_orbeccen","eccentricity",1.,0,.999999),
                ("pl_orbincl","inclination_deg",1.,0,180),("st_rad","host_radius_km",695700.,0,1e10),
                ("st_teff","host_temperature_k",1.,0,1e6)):
                try:
                    value=float(row.get(source,""))*scale
                    if math.isfinite(value) and lo<=value<=hi:
                        item[field]=value
                except (TypeError,ValueError):
                    pass
            planets.append(item)
    assert len(stars)>10000 and len(planets)>1000, "Catalog unexpectedly small"
    objects=[o for o in seed["objects"] if o["kind"]=="galaxy" or o["id"]=="Sun"]+stars+planets
    target=ROOT/"site/catalog.json"
    temporary=target.with_suffix('.tmp')
    temporary.write_text(json.dumps({"label":"HYG v4.1 + NASA + curated galaxies","objects":objects},ensure_ascii=False,separators=(",",":"),allow_nan=False),encoding="utf-8")
    temporary.replace(target)
    print(f"Generated {len(objects)} records ({len(stars)} stars, {len(planets)} planets)")
if __name__=="__main__":
    build()
