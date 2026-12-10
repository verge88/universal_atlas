"""Install catalogued scientific maps in isolated, atomically published packs."""
import argparse
import contextlib
import hashlib
import json
import math
import os
from pathlib import Path
import re
import shutil
import sys
import time
from urllib.request import Request, urlopen
from urllib.error import HTTPError

GIB=1024**3
BODIES=("mars","moon","mercury")
RADII={"mars":3396190,"moon":1737400,"mercury":2439400}

def atomic_text(path,text):
    tmp=path.with_suffix(".tmp")
    tmp.write_text(text,encoding="utf-8")
    for attempt in range(10):
        try:tmp.replace(path);break
        except PermissionError:
            if attempt==9:raise
            time.sleep(.05)

def status(root,text):
    print(text,flush=True)
    atomic_text(root/"status.txt",text+"\n")

def disk(path,needed):
    if shutil.disk_usage(path).free<needed:
        raise OSError(f"Need {needed/GIB:.1f} GiB free on the installation drive")

def read_json(path):
    try:return json.loads(path.read_text(encoding="utf-8"))
    except (OSError,ValueError):return {}

def sha256(path):
    digest=hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda:stream.read(4*1024*1024),b""):digest.update(chunk)
    return digest.hexdigest()

def download(url,target,report,opener=urlopen):
    # Only catalogued HTTPS USGS URLs enter this function in production.
    part=target.with_suffix(".part")
    meta=part.with_suffix(".resume.json")
    saved=read_json(meta)
    if target.is_file():
        record=read_json(target.with_suffix(".download.json"))
        if record.get("url")==url and record.get("bytes")==target.stat().st_size and record.get("sha256")==sha256(target):
            return record
        target.unlink()
    offset=part.stat().st_size if part.is_file() else 0
    validator=saved.get("validator")
    if saved.get("url")!=url or not validator or offset>saved.get("total",0):
        offset=0
    headers={"User-Agent":"UniversalAtlas scientific map installer","Accept-Encoding":"identity"}
    if offset:headers.update({"Range":f"bytes={offset}-","If-Range":validator})
    try:response=opener(Request(url,headers=headers),timeout=90)
    except HTTPError as exc:
        if exc.code!=416 or not offset:raise
        part.unlink(missing_ok=True);meta.unlink(missing_ok=True)
        return download(url,target,report,opener)
    with response:
        if response.geturl().split("/")[0]!="https:" and url.startswith("https:"):
            raise ValueError("insecure download redirect")
        length=int(response.headers.get("Content-Length","0"))
        code=response.status
        actual=response.headers.get("ETag") or response.headers.get("Last-Modified")
        if actual and actual.startswith("W/"):actual=response.headers.get("Last-Modified")
        if code==206:
            match=re.fullmatch(r"bytes (\d+)-(\d+)/(\d+)",response.headers.get("Content-Range",""))
            if not offset or not match or int(match[1])!=offset or int(match[3])!=saved.get("total") or actual!=validator:
                part.unlink(missing_ok=True);meta.unlink(missing_ok=True)
                raise ValueError("server changed partial download; retry from zero")
            total=int(match[3])
        elif code==200:
            offset=0;total=length
        else:raise ValueError(f"unexpected HTTP status {code}")
        if total<=0 or total>40*GIB:raise ValueError("missing or excessive source length")
        disk(target.parent,total-offset+GIB)
        atomic_text(meta,json.dumps({"url":url,"validator":actual,"total":total}))
        done=offset;last=0.
        with part.open("ab" if offset else "wb") as stream:
            while True:
                block=response.read(4*1024*1024)
                if not block:break
                done+=len(block)
                if done>total:raise IOError("server exceeded expected length")
                stream.write(block)
                if time.monotonic()-last>1:
                    report(f"Downloading {target.stem}: {done*100/total:.1f}% ({done/GIB:.2f}/{total/GIB:.2f} GiB)")
                    last=time.monotonic()
        if done!=total:raise IOError("incomplete download; saved for retry")
    record={"url":url,"bytes":total,"sha256":sha256(part)}
    part.replace(target)
    atomic_text(target.with_suffix(".download.json"),json.dumps(record,indent=2))
    meta.unlink(missing_ok=True)
    return record

def verify_layout(source,body):
    # Never assert --confirm-layout blindly. Only accept documented full-world
    # north-up geographic/equidistant cylindrical maps with a centered seam.
    from osgeo import gdal,osr
    from import_scientific_planet import source_info
    w,h,bands=source_info(source)
    ds=gdal.Open(str(source))
    crs=ds.GetSpatialRef()
    if crs is None or abs(crs.GetSemiMajor()/RADII[body]-1)>.02:
        raise ValueError("unexpected planetary coordinate system")
    projection=(crs.GetAttrValue("PROJECTION") or "").lower()
    if not crs.IsGeographic() and projection not in ("equirectangular","equidistant_cylindrical","simple_cylindrical"):
        raise ValueError("source needs explicit reprojection")
    if crs.IsProjected() and abs(crs.GetProjParm("standard_parallel_1",0))>.01:
        raise ValueError("non-equatorial standard parallel")
    geo=crs.CloneGeogCS()
    crs.SetAxisMappingStrategy(osr.OAMS_TRADITIONAL_GIS_ORDER)
    geo.SetAxisMappingStrategy(osr.OAMS_TRADITIONAL_GIS_ORDER)
    trans=osr.CoordinateTransformation(crs,geo)
    gt=ds.GetGeoTransform()
    if gt[1]<=0 or gt[5]>=0 or abs(gt[2])+abs(gt[4])>1e-8:raise ValueError("rotated source")
    midpoint,_lat,_=trans.TransformPoint(gt[0]+w*.5*gt[1],gt[3]+h*.5*gt[5])
    centered=abs((midpoint+180)%360-180)<.02
    shifted=abs(abs((midpoint+180)%360-180)-180)<.02
    if not centered and not shifted:raise ValueError("unrecognized longitude origin")
    longitude_shift=.5 if shifted else 0.
    for x,y,lon,lat in [(w*.25,h*.5,-90,0),(w*.75,h*.5,90,0),(w*.5,h*.25,0,45),(w*.5,h*.75,0,-45),(w*.5,h*.5,0,0)]:
        lon+=longitude_shift*360.
        a,b,_=trans.TransformPoint(gt[0]+x*gt[1],gt[3]+y*gt[5])
        if abs((a-lon+180)%360-180)>.02 or abs(b-lat)>.02:
            raise ValueError("source longitude/latitude layout does not match the renderer")
    return w,h,bands,longitude_shift

def install(root,width):
    from import_scientific_planet import CATALOG,import_map
    products={p["body"]:p for p in json.loads(CATALOG.read_text(encoding="utf-8"))["maps"]}
    scientific=root/"data"/"scientific"
    work=root/"science-cache"
    scientific.mkdir(parents=True,exist_ok=True);work.mkdir(exist_ok=True)
    errors=[]
    for body in BODIES:
        final=scientific/f"{body}-{width}"
        if (final/"ready.txt").is_file() and (final/"data"/"surface-pages"/body/"index.txt").is_file() and (final/"data"/"textures"/"ultra"/(body+".jpg")).is_file():
            status(work,f"{body}: already installed")
            continue
        try:
            product=products[body];url=product["download"]
            if not url.startswith("https://planetarymaps.usgs.gov/mosaic/"):raise ValueError("unapproved source")
            status(work,f"{body}: checking source and free disk space")
            disk(work,12*GIB if width==32768 else 25*GIB)
            source=work/url.rsplit("/",1)[1]
            record=download(url,source,lambda msg:status(work,msg))
            status(work,f"{body}: verifying GeoTIFF coordinates")
            w,h,bands,longitude_shift=verify_layout(source,body)
            if w<width:raise ValueError("source is smaller than selected resolution")
            stage=scientific/f".{body}-{width}.stage"
            stage.mkdir(exist_ok=True)
            identity=json.dumps({"sha256":record["sha256"],"width":width,"format":2,"longitude_shift":longitude_shift},sort_keys=True)
            if not (stage/"identity.json").is_file() or (stage/"identity.json").read_text()!=identity:
                shutil.rmtree(stage);stage.mkdir()
                atomic_text(stage/"identity.json",identity)
            # Clean only our own abandoned scratch directories after interruption.
            for path in stage.glob("atlas-science-*"):
                if path.is_dir():shutil.rmtree(path)
            depth=int(math.log2(width/512))
            total_pages=2*(4**(depth+1)-1)
            existing=sum(p.stat().st_size for p in (stage/"data"/"surface-pages"/body).glob("*.rgba") if p.is_file())
            disk(work,width*width//2*bands+max(0,total_pages*130*130*4-existing)+GIB)
            status(work,f"{body}: preparing {width//1024}K virtual pages")
            # Progress is also persisted for the native HUD. Avoid recursive print.
            original=sys.stdout
            class Reporter:
                def write(self,text):
                    if text.strip():
                        original.write(text);original.flush()
                        atomic_text(work/"status.txt",text.strip()+"\n")
                def flush(self):original.flush()
            with contextlib.redirect_stdout(Reporter()):
                import_map(source,body,stage,width,True,resume=True,longitude_shift=longitude_shift)
            atomic_text(stage/"ready.txt",identity)
            if final.exists():raise OSError("existing incomplete destination; move it aside")
            stage.rename(final)
            status(work,f"{body}: installed {width//1024}K")
        except Exception as exc:
            errors.append(f"{body}: {exc}")
            status(work,errors[-1])
    if errors:raise RuntimeError("; ".join(errors))
    status(work,"All scientific maps installed")

def main():
    p=argparse.ArgumentParser()
    p.add_argument("--root",type=Path,required=True)
    p.add_argument("--width",type=int,choices=(32768,65536),required=True)
    a=p.parse_args()
    try:install(a.root.resolve(),a.width)
    except Exception as exc:
        status(a.root/"science-cache",f"Installation incomplete: {exc}")
        raise SystemExit(1)
if __name__=="__main__":main()
