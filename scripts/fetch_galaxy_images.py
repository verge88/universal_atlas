"""Cache real survey cutouts for native galaxy rendering.

DSS2 colour (CDS HiPS2FITS) for the seven curated nearby galaxies;
SDSS DR17 optical colour cutouts for a bounded additional sample.
Unavailable images are never replaced with fake photos.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import math
from pathlib import Path
from urllib.parse import urlencode
from urllib.request import Request, urlopen

ROOT = Path(__file__).resolve().parents[1]
DSS = "https://alasky.cds.unistra.fr/hips-image-services/hips2fits"
SDSS = "https://skyserver.sdss.org/dr17/SkyServerWS/ImgCutout/getjpeg"
LEGACY = "https://www.legacysurvey.org/viewer/jpeg-cutout"
FOV = {"Andromeda (M31)": 5, "Triangulum (M33)": 2,
       "Large Magellanic Cloud": 16, "Small Magellanic Cloud": 8,
       "M87": .4, "Centaurus A": 1.5, "M81": .8}

def seed(identifier):
    h = 2166136261
    for b in identifier.encode("utf-8"):
        h = ((h ^ b) * 16777619) & 0xffffffff
    return h

def filename(identifier):
    key = "".join(c if c.isascii() and c.isalnum() else "_" for c in identifier)
    return f"{seed(identifier)}-{key}.jpg"

def image_request(o):
    identifier = o["id"]
    ra, dec = float(o["ra"]), float(o["dec"])
    if identifier in FOV:
        params = dict(hips="CDS/P/DSS2/color", width=768, height=768,
                      fov=FOV[identifier], projection="TAN", coordsys="icrs",
                      ra=ra, dec=dec, format="jpg")
        return DSS+"?"+urlencode(params), "CDS / DSS2 color"
    if identifier.startswith("SDSS "):
        # Approximate angular field from a synthetic model radius and catalog distance.
        # Not a measured isophotal diameter; angular-diameter distance for flat LCDM.
        radius = 10000 + seed(identifier) % 20001
        distance = float(o["distance"])/(1+float(o.get("z", 0)))
        fov = math.degrees(2*math.atan(radius/max(1., distance)))
        scale = max(.08, min(2., fov*3600/512))
        params = dict(ra=ra, dec=dec, width=512, height=512, scale=scale, opt="")
        return SDSS+"?"+urlencode(params), "SDSS DR17 / ImgCutout"
    return None

def valid_jpeg(data):
    return 1024 < len(data) <= 8*1024*1024 and data.startswith(b"\xff\xd8") and data.endswith(b"\xff\xd9")

def legacy_request(o):
    ra, dec = float(o["ra"]), float(o["dec"])
    radius = float(o.get("extent_pc") or (10000 + seed(o["id"]) % 20001))
    distance = float(o["distance"])/(1+float(o.get("z", 0)))
    fov = math.degrees(2*math.atan(radius/max(1., distance)))
    scale = max(.262, min(2., fov*3600/512))
    params = dict(ra=ra, dec=dec, width=512, height=512,
                  pixscale=scale, layer="ls-dr9")
    return LEGACY+"?"+urlencode(params), "DESI Legacy Imaging Surveys DR9"

def fetch_one(o, directory, cached=None):
    path = directory / filename(o["id"])
    if cached and path.exists() and valid_jpeg(path.read_bytes()):
        return cached
    request = image_request(o)
    requests = [request] if request else []
    if o["id"].startswith("SDSS ") or o["id"].startswith("DESI "):
        # The SDSS DR17 cutout database failed in the first CI run.
        # Try the independent Legacy Imaging Surveys before SDSS.
        requests.insert(0, legacy_request(o))
    for url, source in requests:
        try:
            req = Request(url, headers={"User-Agent": "UniversalAtlas/galaxy-images"})
            with urlopen(req, timeout=12) as response:
                data = response.read(8*1024*1024+1)
            if not valid_jpeg(data):
                raise ValueError("invalid or oversized JPEG")
            tmp = path.with_suffix(".tmp")
            tmp.write_bytes(data)
            tmp.replace(path)
            return dict(id=o["id"], filename=path.name, source=source, url=url)
        except (OSError, ValueError) as e:
            print(f"Galaxy image unavailable: {o['id']} ({source}): {e}", flush=True)
    return None

def build(directory, catalog=None, limit=24, offset=0, desi=None):
    directory = Path(directory)
    directory.mkdir(parents=True, exist_ok=True)
    records = json.loads((ROOT/"site/seed.json").read_text(encoding="utf-8"))["objects"]
    records = [o for o in records if o["id"] in FOV]
    if catalog and Path(catalog).exists():
        remote = json.loads(Path(catalog).read_text(encoding="utf-8"))["objects"]
        remote = [o for o in remote if o["id"].startswith("SDSS ")]
        records += remote[offset:offset+limit]
    if desi and Path(desi).exists():
        remote = json.loads(Path(desi).read_text(encoding="utf-8"))["objects"]
        remote = [o for o in remote if o["kind"] == "galaxy" and o["id"].startswith("DESI ")]
        records += remote[offset:offset+limit]
    # Do not let a 32-bit filename collision associate the wrong photograph.
    manifest = directory/"sources.json"
    old = json.loads(manifest.read_text(encoding="utf-8")) if manifest.exists() else []
    owners = {r["filename"]: r["id"] for r in old}
    selected = []
    for o in records:
        name = filename(o["id"])
        if name in owners and owners[name] != o["id"]:
            print("Galaxy image hash collision; skipping", o["id"])
            continue
        owners[name] = o["id"]
        selected.append(o)
    by_id = {r['id']: r for r in old}
    with ThreadPoolExecutor(max_workers=4) as executor:
        results = list(executor.map(lambda o: fetch_one(o, directory, by_id.get(o['id'])), selected))
    merged = {r["id"]:r for r in old}
    for record in results:
        if record:
            merged[record["id"]] = record
    manifest.write_text(json.dumps(list(merged.values()), indent=2), encoding="utf-8")
    print(f"Galaxy images available: {sum(r is not None for r in results)}/{len(selected)}", flush=True)

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--output", type=Path, default=ROOT/"build/native-data/galaxy-images")
    p.add_argument("--catalog", type=Path, default=ROOT/"site/galaxies.json")
    p.add_argument("--desi", type=Path, default=ROOT/"site/desi_dr1.json")
    p.add_argument("--limit", type=int, default=24)
    p.add_argument("--offset", type=int, default=0)
    a = p.parse_args()
    if a.limit < 0 or a.offset < 0:
        p.error("limit and offset must be nonnegative")
    build(a.output, a.catalog, a.limit, a.offset, a.desi)
