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

OBSERVED = {
    "ceres": ("https://dawngis.dlr.de/data/Ceres/mosaics/HAMO/clear/Ceres_HAMO_mosaic_global.png", "NASA/JPL-Caltech/UCLA/MPS/DLR/IDA", "Dawn HAMO clear-filter mosaic"),
    "vesta": ("https://dawngis.dlr.de/data/Vesta/mosaics/HAMO/truecolor/Vesta_true_color_HAMO-1-2_global.jp2", "NASA/JPL-Caltech/UCLA/MPS/DLR/IDA", "Dawn HAMO true-color mosaic"),
    "bennu": ("https://svs.gsfc.nasa.gov/vis/a000000/a005000/a005069/Bennu_global_ShapeV20_GndControl_ROLOphase_ALBEDO_8bit_v6_print.jpg", "NASA/University of Arizona/CSA/York University/MDA; NASA SVS", "OSIRIS-REx albedo map, incomplete polar coverage"),
}

# DLR publishes a smaller image of the same true-color Dawn mosaic.
# Its full-resolution JP2 has exceeded our download limit in Actions.
OBSERVED_PREVIEWS = {
    "vesta": "https://dawngis.dlr.de/data/Vesta/mosaics/HAMO/truecolor/Vesta_true_color_HAMO-1-2.png"
}

def cached_map(name, urls, observed=False):
    """Reuse only an intact, attributed map from the exact approved source."""
    try:
        records = json.loads((ROOT / "manifest.json").read_text(encoding="utf-8"))
        record = next((r for r in records if r.get("name") == name), None)
        if not record or record.get("missing") or record.get("url") not in urls or not record.get("credit"):
            return None
        if observed and not record.get("source_sha256"):
            return None
        data = (ROOT / (name + ".jpg")).read_bytes()
        if hashlib.sha256(data).hexdigest() != record.get("sha256"):
            return None
        with Image.open(io.BytesIO(data)) as im:
            im.load()
            w,h = im.size
            if im.format != "JPEG" or not 512 <= w <= 8192 or w != 2*h or list(im.size) != record.get("size"):
                return None
        print(f"Cached observed/credited map {name}: {w}x{h}", flush=True)
        return record
    except (OSError,ValueError,TypeError,AttributeError,Image.DecompressionBombError):
        return None

def fetch_observed(entry):
    name,(url,credit,kind)=entry
    preview=OBSERVED_PREVIEWS.get(name)
    urls=[preview,url] if preview else [url]
    old=cached_map(name,urls,observed=True)
    if old:
        return old
    for candidate in urls:
        record=fetch_observed_url(name,candidate,credit,kind+("; published reduced-resolution preview" if candidate==preview else ""))
        if record:
            return record
    return None

def fetch_observed_url(name,url,credit,kind):
    target=ROOT/(name+".jpg")
    try:
        req=urllib.request.Request(url,headers={"User-Agent":"UniversalAtlas scientific maps"})
        with urllib.request.urlopen(req,timeout=40) as response:
            data=response.read(192*1024*1024+1)
        if len(data)>192*1024*1024:
            raise ValueError("map exceeds size budget")
        Image.MAX_IMAGE_PIXELS=400_000_000
        with Image.open(io.BytesIO(data)) as im:
            w,h=im.size
            if w<512 or abs(w/h-2.)>.02 or w>40000:
                raise ValueError(f"not a 2:1 full globe: {w}x{h}")
            width=min(8192,w)
            # JPEG2000 supports reduced-resolution decoding, limiting RAM.
            if im.format=="JPEG2000":
                reduction=0
                while w//(2**(reduction+1))>=width:reduction+=1
                im.reduce=reduction
            im=im.convert("RGB").resize((width,width//2),Image.Resampling.LANCZOS)
            tmp=target.with_suffix(".tmp")
            im.save(tmp,format="JPEG",quality=94,subsampling=0)
            tmp.replace(target)
        print(f"Observed map {name}: {width}x{width//2}",flush=True)
        return dict(name=name,url=url,credit=credit,kind=kind,license="mission imagery; attribution retained",size=[width,width//2],source_size=[w,h],source_sha256=hashlib.sha256(data).hexdigest(),sha256=hashlib.sha256(target.read_bytes()).hexdigest())
    except (OSError,ValueError,Image.DecompressionBombError) as exc:
        print(f"Observed map {name} unavailable: {exc}",flush=True)
        return None

def fetch(entry):
    name, (urls, credit, license_, kind) = entry
    rec = dict(name=name, credit=credit, license=license_, kind=kind)
    target = ROOT / (name + ".jpg")
    old=cached_map(name,urls)
    if old:
        return old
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
    # Fetch real maps first; neither a network retry nor a fictional map
    # should overwrite an already validated observed map of the same body.
    records=[]
    observed_names=set()
    for entry in OBSERVED.items():
        record=fetch_observed(entry)
        if record:
            records.append(record)
            observed_names.add(entry[0])
        elif entry[0] not in SOURCES:
            (ROOT / (entry[0] + ".jpg")).unlink(missing_ok=True)
            records.append(dict(name=entry[0],url=entry[1][0],missing=True,fallback="procedural"))
    with ThreadPoolExecutor(max_workers=3) as pool:
        records.extend(pool.map(fetch,[(name,source) for name,source in SOURCES.items() if name not in observed_names]))
    (ROOT/"manifest.json").write_text(json.dumps(records,indent=2),encoding="utf-8")
    (ROOT/"CREDITS.txt").write_text("\n".join(f"{name}: {credit}; {url}" for name,(url,credit,kind) in OBSERVED.items())+"\n"+"Vesta preview of DLR Dawn true-color mosaic: "+OBSERVED_PREVIEWS["vesta"]+"\n"+"Solar System Scope fictional dwarf maps: CC BY 4.0 https://creativecommons.org/licenses/by/4.0/ https://www.solarsystemscope.com/textures/\nPluto: NASA/JHUAPL/SwRI PIA11707 https://science.nasa.gov/photojournal/pluto-color-map/\n",encoding="utf-8")
if __name__=="__main__":
    main()
