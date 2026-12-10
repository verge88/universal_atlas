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
try:
    from .build_surface_pages import RES, SIDE, tiles, sample_page, NORMAL, U, V
except ImportError:
    from build_surface_pages import RES, SIDE, tiles, sample_page, NORMAL, U, V
from urllib.request import Request, urlopen
import hashlib
import shutil

ROOT = Path(__file__).resolve().parents[1]
CATALOG = Path(__file__).with_name("scientific-planet-sources.json")
if not CATALOG.is_file(): CATALOG = ROOT / "native/engine/assets/scientific-planet-sources.json"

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

def regional_tiles(depth, region=None, global_depth=4):
    # Geographic east longitude matches the texture's negative-Z convention.
    if region is not None:
        lon,lat,radius=map(math.radians,region)
        if not (-math.pi <= lon <= math.pi and -math.pi/2 <= lat <= math.pi/2 and 0 < radius <= math.pi):
            raise ValueError("region: longitude [-180,180], latitude [-90,90], radius (0,180]")
        axis=np.array([math.cos(lat)*math.cos(lon),math.sin(lat),-math.cos(lat)*math.sin(lon)])
    for level,layer in tiles(depth):
        if region is None or level <= global_depth:
            yield level,layer
            continue
        selected=[]
        for tile in layer:
            face,u,v,size,_=tile
            p=NORMAL[face]+(u+size*.5)*U[face]+(v+size*.5)*V[face]
            p=p/np.linalg.norm(p)
            # Conservative angular bound from cube coordinate derivatives.
            bound=min(math.pi,size*math.sqrt(2.))
            if float(np.dot(axis,p))>=math.cos(min(math.pi,radius+bound)):
                selected.append(tile)
        yield level,selected

def download_original(body,directory):
    products=json.loads(CATALOG.read_text(encoding="utf-8"))["maps"]
    product=next(p for p in products if p["body"]==body)
    url=product.get("download")
    if not url or not url.startswith("https://planetarymaps.usgs.gov/"):
        raise ValueError("no catalogued single-file USGS download; obtain and assemble the source manually")
    directory.mkdir(parents=True,exist_ok=True)
    target=directory/url.rsplit("/",1)[1]
    if target.is_file():
        source_info(target)
        print(f"Using existing validated source {target}",flush=True)
        return target
    temp=target.with_suffix(".part")
    digest=hashlib.sha256()
    # Do not silently substitute other imagery. Preserve the original.
    with urlopen(Request(url,headers={"User-Agent":"UniversalAtlas scientific map importer"}),timeout=120) as response:
        length=int(response.headers.get("Content-Length","0"))
        if length and shutil.disk_usage(directory).free<length:
            raise OSError("insufficient free disk space for original GeoTIFF")
        with temp.open("wb") as stream:
            total=0
            while True:
                block=response.read(4*1024*1024)
                if not block:break
                stream.write(block);digest.update(block);total+=len(block)
            if length and total!=length:raise IOError("incomplete download")
    # GeoTIFF detection by GDAL, not the URL or server content type alone.
    source_info(temp)
    temp.replace(target)
    target.with_suffix(".download.json").write_text(json.dumps({"url":url,"sha256":digest.hexdigest(),"bytes":total,"credit":product["credit"]},indent=2),encoding="utf-8")
    return target

def import_map(source,body,out,width,layout_confirmed,region=None,resume=False,longitude_shift=0.):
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
    for level,layer in regional_tiles(depth,region):
        if not layer:continue
        size=4*RES*(2**level)
        if resume and all((dest/f"{tile[-1]}.rgba").is_file() and (dest/f"{tile[-1]}.rgba").stat().st_size==SIDE*SIDE*4 for tile in layer) and (size!=8192 or preview.is_file()):
            count+=len(layer)
            print(f"{body}: level {level}/{depth}, {count} pages already prepared",flush=True)
            continue
        with tempfile.TemporaryDirectory(prefix="atlas-science-",dir=out) as tmp:
            raw=Path(tmp)/"mip.bin"
            run("gdal_translate","-q","--config","GDAL_CACHEMAX","256",
                "-of","ENVI","-co","INTERLEAVE=BIP","-ot","Byte",
                "-r","average","-outsize",size,size//2,source,raw)
            if raw.stat().st_size != size*(size//2)*bands:
                raise RuntimeError("unexpected raw raster length")
            pixels=np.memmap(raw,dtype=np.uint8,mode="r",shape=(size//2,size,bands))
            if size==8192:
                preview_pixels=np.asarray(pixels[:,:,0] if bands==1 else pixels)
                if longitude_shift:preview_pixels=np.roll(preview_pixels,-int(size*longitude_shift),axis=1)
                image=Image.fromarray(preview_pixels)
                temp_preview=preview.with_suffix(".tmp")
                image.save(temp_preview,format="JPEG",quality=95,subsampling=0)
                temp_preview.replace(preview)
                del image,preview_pixels
            for tile in layer:
                path=dest/f"{tile[-1]}.rgba"
                if resume and path.is_file() and path.stat().st_size==SIDE*SIDE*4:
                    count+=1
                    continue
                page=sample_page(pixels,tile,longitude_shift)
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
              "regional_high_detail":region,"global_complete_depth":min(depth,4) if region else depth,
              "layout":"north up, longitude -180..180 east positive","source_longitude_shift":longitude_shift,
              "processing":"GDAL average resampling; bordered cube-sphere virtual pages; 8K orbital preview; not radiometrically recalibrated"}
    (dest/"source.json").write_text(json.dumps(metadata,indent=2),encoding="utf-8")
    preview.with_suffix(".json").write_text(json.dumps(metadata,indent=2),encoding="utf-8")
    print(f"Completed {count} virtual pages; preview {preview}",flush=True)

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--body",required=True,choices=["mars","earth_daymap","moon","mercury","venus_surface"])
    inputs=parser.add_mutually_exclusive_group(required=True)
    inputs.add_argument("--input",type=Path)
    inputs.add_argument("--download",action="store_true",help="download the catalogued original GeoTIFF from USGS")
    parser.add_argument("--source-dir",type=Path,default=Path("science-sources"))
    parser.add_argument("--out",required=True,type=Path)
    parser.add_argument("--width",type=int,choices=[32768,65536],default=32768)
    parser.add_argument("--confirm-layout",action="store_true",help="I verified the global equirectangular coordinate convention")
    parser.add_argument("--region",type=float,nargs=3,metavar=("LON","LAT","RADIUS_DEG"),help="global 8K coverage plus higher levels only around this geographic cap")
    args=parser.parse_args()
    if not args.confirm_layout:parser.error("--confirm-layout is required after verifying source coordinates")
    source=download_original(args.body,args.source_dir) if args.download else args.input
    import_map(source,args.body,args.out,args.width,args.confirm_layout,args.region)

if __name__=="__main__":
    main()
