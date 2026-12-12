"""Convert a local Mars HRSC/HiRISE DTM to a bounded regional elevation patch.
Requires GDAL Python bindings and NumPy. Reproject to verified Mars geographic
east-positive longitude, planetocentric latitude, north-up first. Elevations
must be metres relative to the same MOLA areoid (not absolute radii).
"""
import argparse
import hashlib
import json
from pathlib import Path
import numpy as np
from osgeo import gdal

def convert(source,out,credit,offset,confirmed):
    if not np.isfinite(offset):
        raise ValueError("vertical offset must be finite")
    if not confirmed:
        raise ValueError("verify geographic coordinate convention and MOLA vertical datum")
    ds=gdal.Open(str(source))
    if ds is None or ds.RasterCount!=1:
        raise ValueError("expected single-band geographic Mars DTM")
    crs=ds.GetSpatialRef()
    if crs is None or not crs.IsGeographic() or not 3300000 < crs.GetSemiMajor() < 3500000:
        raise ValueError("expected Mars geographic CRS; reproject explicitly")
    if abs(crs.GetAngularUnits()-np.pi/180)>1e-9:
        raise ValueError("expected geographic degrees")
    w,h=ds.RasterXSize,ds.RasterYSize
    if not (8<=w<=4096 and 8<=h<=4096):
        raise ValueError("crop to 8..4096 native samples per side; no automatic upscaling")
    west,dx,rx,north,ry,dy=ds.GetGeoTransform()
    east,south=west+w*dx,north+h*dy
    if not (dx>0 and dy<0 and abs(rx)+abs(ry)<1e-12 and -180<=west<east<=180 and -90<=south<north<=90 and east-west<=30 and north-south<=30):
        raise ValueError("north-up east-positive patch required; split longitude seam")
    band=ds.GetRasterBand(1)
    raw=band.ReadAsArray().astype(np.float64)
    nodata=band.GetNoDataValue()
    valid=np.isfinite(raw)
    if nodata is not None: valid &= raw!=nodata
    valid &= band.GetMaskBand().ReadAsArray()!=0
    values=raw*(band.GetScale() if band.GetScale() is not None else 1.)+(band.GetOffset() or 0.)+offset
    if not valid.any() or not np.isfinite(values[valid]).all() or np.min(values[valid]) < -12000 or np.max(values[valid]) > 25000:
        raise ValueError("invalid elevations; check areoid, units, nodata")
    datum=float(np.round((np.min(values[valid])+np.max(values[valid]))/2))
    q=np.round((values[valid]-datum)*10)
    if np.max(np.abs(q))>32767:
        raise ValueError("height span exceeds decimetre format; crop region")
    packed=np.full((h,w),-32768,dtype="<i2")
    packed[valid]=q.astype(np.int16)
    out.parent.mkdir(parents=True,exist_ok=True)
    temp=out.with_suffix(".tmp")
    with temp.open("wb") as stream:
        stream.write(f"UAR1 {w} {h} {west:.15g} {east:.15g} {south:.15g} {north:.15g} {datum:.15g}\n".encode("ascii"))
        stream.write(packed.tobytes())
    temp.replace(out)
    digest=hashlib.sha256()
    with source.open("rb") as stream:
        for chunk in iter(lambda:stream.read(1024*1024),b""): digest.update(chunk)
    out.with_suffix(".json").write_text(json.dumps({"source":source.name,"sha256":digest.hexdigest(),"credit":credit,"dimensions":[w,h],"bounds":[west,south,east,north],"datum":"MOLA areoid; user verified","vertical_adjustment_m":offset,"quantization_m":.1},indent=2),encoding="utf-8")

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--input",type=Path,required=True)
    p.add_argument("--out",type=Path,required=True)
    p.add_argument("--credit",required=True)
    p.add_argument("--vertical-offset",type=float,default=0.)
    p.add_argument("--confirm-datum",action="store_true")
    a=p.parse_args()
    convert(a.input,a.out,a.credit,a.vertical_offset,a.confirm_datum)
if __name__=="__main__":main()
