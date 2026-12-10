"""Prepare optional graphics assets. No source observations are redistributed.
Install: pip install -r tools/graphics/requirements.txt
"""
import argparse
import hashlib
import json
import struct
from pathlib import Path
import numpy as np
import OpenEXR
import PyOpenColorIO as ocio
from astropy.io import fits

def write_uaf(path, pixels):
    a = np.ascontiguousarray(pixels, dtype="<f4")
    if a.ndim != 3 or a.shape[2] != 4 or not np.isfinite(a).all():
        raise ValueError("expected finite HxWx4")
    h,w,_ = a.shape
    if not (0 < w <= 8192 and 0 < h <= 8192 and a.size <= 32*1024*1024):
        raise ValueError("asset too large")
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("wb") as stream:
        stream.write(struct.pack("<4sII", b"UAF1", w, h))
        stream.write(a.tobytes())

def rgba(gray):
    return np.stack((gray,gray,gray,np.ones_like(gray)),axis=-1).astype(np.float32)

def observation(args):
    # The user selects a calibrated, quiet-Sun continuum intensity crop.
    # No automatic interpretation of magnetograms, EUV or raw instrument data.
    with fits.open(args.fits, memmap=False) as hdus:
        hdu = hdus[args.hdu]
        data = np.asarray(hdu.data,dtype=np.float32)
        if data.ndim != 2:
            raise ValueError("choose a 2D calibrated intensity HDU")
        if args.crop:
            x,y,w,h = args.crop
            if min(x,y)<0 or min(w,h)<16 or x+w>data.shape[1] or y+h>data.shape[0]:
                raise ValueError("invalid crop")
            data = data[y:y+h,x:x+w]
        finite = np.isfinite(data)
        if finite.mean()<.98:
            raise ValueError("crop contains too many invalid pixels")
        lo,hi=np.percentile(data[finite],[2,98])
        if hi<=lo:
            raise ValueError("flat observation")
        data=np.where(finite,data,np.median(data[finite]))
        gray=np.clip((data-lo)/(hi-lo),0,1)
        # Mirror tile avoids a hard seam without inventing unseen solar geography.
        gray=np.concatenate((gray,gray[:,::-1]),axis=1)
        gray=np.concatenate((gray,gray[::-1,:]),axis=0)
        rgb=rgba(gray)
        args.out.mkdir(parents=True,exist_ok=True)
        write_uaf(args.out/"photosphere.uaf",rgb)
        with OpenEXR.File({"compression":OpenEXR.ZIP_COMPRESSION},{"RGBA":rgb}) as exr:
            exr.write(str(args.out/"photosphere.exr"))
        meta={"source":args.source,"instrument":args.instrument,"date_obs":str(hdu.header.get("DATE-OBS","unknown")),
              "sha256":hashlib.sha256(args.fits.read_bytes()).hexdigest(),"hdu":args.hdu,"crop":args.crop,
              "credit":args.credit,"processing":"percentile-normalized mirrored intensity crop; visual material, not calibrated radiance"}
        (args.out/"photosphere.json").write_text(json.dumps(meta,indent=2),encoding="utf-8")

def exr_import(args):
    with OpenEXR.File(str(args.exr)) as file:
        channels=file.channels()
        if "RGBA" in channels: rgb=channels["RGBA"].pixels.astype(np.float32)
        elif "RGB" in channels:
            c=channels["RGB"].pixels.astype(np.float32)
            rgb=np.concatenate((c,np.ones((*c.shape[:2],1),dtype=np.float32)),axis=2)
        else: raise ValueError("expected RGB or RGBA channels")
    write_uaf(args.out,rgb)

def lut(args):
    cfg=ocio.Config.CreateFromFile(str(args.config))
    processor=cfg.getProcessor(args.input_space,args.display,args.view,ocio.TRANSFORM_DIR_FORWARD).getDefaultCPUProcessor()
    n=33
    v=np.exp2(np.linspace(0,np.log2(17),n,dtype=np.float32))-1
    # Atlas rows are G, columns are B slices of R.
    rgb=np.empty((n,n*n,3),dtype=np.float32)
    for b in range(n):
        rgb[:,b*n:(b+1)*n,0]=v[None,:]
        rgb[:,b*n:(b+1)*n,1]=v[:,None]
        rgb[:,b*n:(b+1)*n,2]=v[b]
    processor.applyRGB(rgb.reshape(-1,3))
    write_uaf(args.out,np.concatenate((np.clip(rgb,0,1),np.ones((n,n*n,1),np.float32)),axis=2))
    args.out.with_suffix(".json").write_text(json.dumps({"input":args.input_space,"display":args.display,"view":args.view,"shaper":"log2(1+x), 0..16","config_sha256":hashlib.sha256(args.config.read_bytes()).hexdigest()},indent=2))

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    sub=parser.add_subparsers(dest="command",required=True)
    p=sub.add_parser("observation");p.add_argument("fits",type=Path);p.add_argument("--hdu",type=int,default=0);p.add_argument("--crop",type=int,nargs=4);p.add_argument("--instrument",choices=["SDO/HMI","Hinode/SOT"],required=True);p.add_argument("--source",required=True);p.add_argument("--credit",required=True);p.add_argument("--out",type=Path,required=True);p.set_defaults(run=observation)
    p=sub.add_parser("exr");p.add_argument("exr",type=Path);p.add_argument("--out",type=Path,required=True);p.set_defaults(run=exr_import)
    p=sub.add_parser("ocio");p.add_argument("config",type=Path);p.add_argument("--input-space",required=True);p.add_argument("--display",required=True);p.add_argument("--view",required=True);p.add_argument("--out",type=Path,required=True);p.set_defaults(run=lut)
    args=parser.parse_args();args.run(args)
if __name__=="__main__":
    main()
