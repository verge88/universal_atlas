"""Download JPL published Voyager/Galileo globe mosaics with their own credits."""
import concurrent.futures
import hashlib
import io
import json
from pathlib import Path
import urllib.request
from PIL import Image

BASE = "https://space.jpl.nasa.gov/tmaps/pix/"
MAPS = {"io":"jup1vss2.jpg","europa":"jup2vss2.jpg","ganymede":"jup3vss2.jpg","callisto":"jup4vss2.jpg","enceladus":"sat2vss2.jpg"}

def fetch(pair):
    name, file = pair
    out = Path("build/native-data/textures")
    out.mkdir(parents=True, exist_ok=True)
    path = out / (name + ".jpg")
    url = BASE + file
    meta = {"file":path.name,"source":url,"credit":"NASA/JPL/Caltech/USGS; Io color mosaic: David Seal / Voyager and Galileo","notes":"Original JPL JPEG, incomplete coverage and processed imagery; grayscale except Io"}
    try:
        if path.exists():
            data = path.read_bytes()
        else:
            req = urllib.request.Request(url, headers={"User-Agent":"UniversalAtlas/0.9.8"})
            with urllib.request.urlopen(req,timeout=45) as r:
                data=r.read(8*1024*1024+1)
        if len(data)>8*1024*1024:
            raise ValueError("Map too large")
        with Image.open(io.BytesIO(data)) as im:
            if im.format!="JPEG" or im.width<512 or im.width!=2*im.height or im.width>4096:
                raise ValueError(f"Unexpected image {im.format} {im.size}")
            im.load()
            meta["size"]=list(im.size)
        tmp=path.with_suffix(".tmp")
        tmp.write_bytes(data)
        tmp.replace(path)
        meta["sha256"]=hashlib.sha256(data).hexdigest()
    except (OSError,ValueError) as exc:
        path.unlink(missing_ok=True)
        meta["missing"]=True
        print(f"{name}: {exc}",flush=True)
    return meta

def main():
    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
        maps=list(pool.map(fetch,MAPS.items()))
    out=Path("build/native-data/textures")
    (out/"satellite-manifest.json").write_text(json.dumps(maps,indent=2))
    (out/"SATELLITE-CREDITS.txt").write_text("Satellite mosaics: NASA/JPL/Caltech/USGS (Io color: David Seal), Voyager/Galileo. Source pages: https://space.jpl.nasa.gov/tmaps/jupiter.html and https://space.jpl.nasa.gov/tmaps/saturn.html. Original JPEGs, not Solar System Scope assets. NASA/JPL image use policy: https://www.jpl.nasa.gov/jpl-image-use-policy/ .\n")
    print(f"Satellite maps validated: {sum(not m.get('missing') for m in maps)}/{len(maps)}")
if __name__=="__main__":
    main()
