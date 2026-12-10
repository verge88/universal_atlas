"""Import a local, original NASA/USGS global raster into Universal Atlas.

Requires GDAL command-line tools, NumPy and Pillow. No full-size image is
decoded into RAM. Input must already be a north-up equirectangular world
with pixel edges at longitude -180/+180 and latitude +90/-90, east-positive.
Use GDAL to reproject or assemble source tiles first; do not relabel a raster.
"""
import argparse
import json
import math
import subprocess
import tempfile
from pathlib import Path
import numpy as np
from PIL import Image
from build_surface_pages import RES, SIDE, tiles, sample_page

ROOT = Path(__file__).resolve().parents[1]
CATALOG = ROOT / "native/engine/assets/scientific-planet-sources.json"

def run(*args):
    subprocess.run([str(x) for x in args], check=True)

def source_info(source):
    info = json.loads(subprocess.check_output(["gdalinfo", "-json", str(source)], text=True))
    w,h = info["size"]
    if w < 32768 or abs(w-2*h)>max(2,w*.005):
        raise ValueError("expected an original global 2:1 map at least 32768 pixels wide")
    transform=info.get("geoTransform")
    if transform and (transform[1]<=0 or transform[5]>=0 or abs(transform[2])+abs(transform[4])>1e-8):
        raise ValueError("expected north-up raster with no rotated axes")
    bands=info["bands"]
    count=len(bands)
    if count not in (1,3) or any(b["type"]!="Byte" for b in bands):
        raise ValueError("normalize source to Byte grayscale or RGB with documented scale first")
    if count==1 and bands[0].get("colorInterpretation")=="Palette":
        raise ValueError("expand paletted imagery to RGB first")
    if count==3 and [b.get("colorInterpretation") for b in bands]!=["Red","Green","Blue"]:
        raise ValueError("expected RGB band order")
    return w,h,count

def import_map(source,body,out,width,layout_confirmed):
    if not layout_confirmed:
        raise ValueError("confirm verified -180..180 east-positive, north-up global layout")
    w,h,bands=source_info(source)
    if width>w or width not in (32768,65536):
        raise ValueError("32K or 64K output must not exceed original source resolution")
    depth=int(math.log2(width/(4*RES)))
    sources=json.loads(CATALOG.read_text(encoding="utf-8"))["maps"]
    product=next(p for p in sources if p["body"]==body)
    dest=out/"data"/"surface-pages"/body
    dest.mkdir(parents=True,exist_ok=True)
    (dest/"index.txt").unlink(missing_ok=True)
    preview=out/"data"/"textures"/"ultra"/(body+".jpg")
    preview.parent.mkdir(parents=True,exist_ok=True)
    count=0
    # ENVI BIP output is a raw interleaved byte raster. Map one mip at a
    # time; OS paging and GDAL block cache keep RAM bounded.
    for level,layer in tiles(depth):
        size=4*RES*(2**level)
        with tempfile.TemporaryDirectory(prefix="atlas-science-") as tmp:
            raw=Path(tmp)/"mip.bin"
            run("gdal_translate","-q","--config","GDAL_CACHEMAX","256",
                "-of","ENVI","-co","INTERLEAVE=PIXEL","-ot","Byte",
                "-r","average","-outsize",size,size//2,source,raw)
            if raw.stat().st_size != size*(size//2)*bands:
                raise RuntimeError("unexpected raw raster length")
            pixels=np.memmap(raw,dtype=np.uint8,mode="r",shape=(size//2,size,bands))
            if size==8192:
                image=Image.fromarray(np.asarray(pixels[:,:,0] if bands==1 else pixels))
                temp_preview=preview.with_suffix(".tmp")
                image.save(temp_preview,format="JPEG",quality=95,subsampling=0)
                temp_preview.replace(preview)
                del image
            for tile in layer:
                path=dest/f"{tile[-1]}.rgba"
                page=sample_page(pixels,tile)
                temp=path.with_suffix(".tmp")
                temp.write_bytes(page.tobytes())
                temp.replace(path)
                count+=1
            del pixels
        print(f"{body}: level {level}/{depth}, {count} pages",flush=True)
    index=dest/"index.tmp"
    index.write_text(f"UA-COLOR-1 {depth} {width} {width//2}\n",encoding="ascii")
    index.replace(dest/"index.txt")
    metadata={"product":product,"local_source":source.name,"source_dimensions":[w,h],
              "page_sampling_dimensions":[width,width//2],"page_count":count,
              "layout":"north up, longitude -180..180 east positive",
              "processing":"GDAL average resampling; bordered cube-sphere virtual pages; 8K orbital preview; not radiometrically recalibrated"}
    (dest/"source.json").write_text(json.dumps(metadata,indent=2),encoding="utf-8")
    preview.with_suffix(".json").write_text(json.dumps(metadata,indent=2),encoding="utf-8")
    print(f"Completed {count} virtual pages; preview {preview}",flush=True)

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--body",required=True,choices=["mars","earth_daymap","moon","mercury","venus_surface"])
    parser.add_argument("--input",required=True,type=Path)
    parser.add_argument("--out",required=True,type=Path)
    parser.add_argument("--width",type=int,choices=[32768,65536],default=32768)
    parser.add_argument("--confirm-layout",action="store_true",help="I verified the global equirectangular coordinate convention")
    args=parser.parse_args()
    import_map(args.input,args.body,args.out,args.width,args.confirm_layout)

if __name__=="__main__":
    main()
