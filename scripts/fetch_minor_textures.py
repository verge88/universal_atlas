"""Bundle dwarf planet imagery before packaging; procedural fallback needs no network."""
import hashlib
import io
import json
from pathlib import Path
import urllib.request
from concurrent.futures import ThreadPoolExecutor
from PIL import Image

ROOT = Path("build/native-data/minor-textures")
SSS = "https://www.solarsystemscope.com/textures/download/"
SOURCES = {
    name: ([SSS + "4k_" + name + "_fictional.jpg", SSS + "2k_" + name + "_fictional.jpg"],
           "Solar System Scope", "CC BY 4.0", "illustrative (fictional)")
    for name in ("ceres", "haumea", "eris", "makemake")
}
SOURCES["pluto"] = (
    ["https://photojournal.jpl.nasa.gov/jpeg/PIA11707.jpg",
     "https://assets.science.nasa.gov/dynamicimage/assets/science/psd/photojournal/pia/pia11/pia11707/PIA11707.jpg"],
    "NASA/JHUAPL/SwRI", "NASA imagery; credit required",
    "New Horizons color mosaic; incomplete coverage")

def fetch(entry):
    name, (urls, credit, license_, kind) = entry
    rec = dict(name=name, credit=credit, license=license_, kind=kind)
    target = ROOT / (name + ".jpg")
    for url in urls:
        try:
            request = urllib.request.Request(url, headers={"User-Agent":"UniversalAtlas/0.11.6"})
            with urllib.request.urlopen(request, timeout=15) as response:
                data = response.read(48*1024*1024+1)
            if len(data)>48*1024*1024:
                raise ValueError("map too large")
            with Image.open(io.BytesIO(data)) as im:
                im.load()
                w,h=im.size
                if im.format!="JPEG" or w<512 or w>8192 or abs(w/h-2.)>.15:
                    raise ValueError(f"unexpected projection dimensions {w}x{h}")
            temp=target.with_suffix(".tmp")
            temp.write_bytes(data)
            temp.replace(target)
            rec.update(url=url,size=[w,h],sha256=hashlib.sha256(data).hexdigest())
            print(name,rec["size"],flush=True)
            return rec
        except (OSError,ValueError) as exc:
            print(name,url,str(exc),flush=True)
    target.unlink(missing_ok=True)
    rec.update(missing=True,fallback="procedural",urls=urls)
    print(name,"procedural fallback",flush=True)
    return rec

def main():
    ROOT.mkdir(parents=True, exist_ok=True)
    with ThreadPoolExecutor(max_workers=3) as pool:
        records=list(pool.map(fetch,SOURCES.items()))
    (ROOT/"manifest.json").write_text(json.dumps(records,indent=2),encoding="utf-8")
    (ROOT/"CREDITS.txt").write_text("Solar System Scope fictional dwarf maps: CC BY 4.0 https://creativecommons.org/licenses/by/4.0/ https://www.solarsystemscope.com/textures/\nPluto: NASA/JHUAPL/SwRI PIA11707 https://science.nasa.gov/photojournal/pluto-color-map/\n",encoding="utf-8")
if __name__=="__main__":
    main()
