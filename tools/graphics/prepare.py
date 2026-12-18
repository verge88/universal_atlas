"""Prepare optional graphics assets. No source observations are redistributed.
Install: pip install -r tools/graphics/requirements.txt
"""
import argparse
import hashlib
import json
import struct
from pathlib import Path
import os
from urllib.error import URLError
from urllib.request import urlopen, Request
from io import BytesIO
from PIL import Image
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

# Fixed, attributed demonstration observations; these are browse images, not
# calibrated radiance. Keep the originals and processing metadata locally.
SOURCES = {
 "hmi": ("https://sdo.gsfc.nasa.gov/assets/img/browse/2024/10/13/20241013_000000_4096_HMIIF.jpg",
         "NASA/SDO and the HMI science team", "2024-10-13"),
 "hinode0": ("https://svs.gsfc.nasa.gov/vis/a000000/a003400/a003412/HinodeGbandClose_stand.HRstills.0060.jpg",
             "NASA/Goddard Space Flight Center Scientific Visualization Studio; Hinode/SOT", "2006-12-13"),
 "hinode1": ("https://svs.gsfc.nasa.gov/vis/a000000/a003400/a003412/HinodeGbandClose_stand.HRstills.0311.jpg",
             "NASA/Goddard Space Flight Center Scientific Visualization Studio; Hinode/SOT", "2006-12-13"),
}
def demo_observations(args):
    args.out.mkdir(parents=True,exist_ok=True)
    metadata={}
    images={}
    for key,(url,credit,date) in SOURCES.items():
        for attempt in range(2):
            try:
                with urlopen(Request(url,headers={"User-Agent":"UniversalAtlas/graphics-materials"}),timeout=45) as response:
                    payload=response.read(16*1024*1024+1)
                break
            except (URLError, TimeoutError, ConnectionError) as exc:
                if not attempt:
                    continue
                if os.getenv("GITHUB_EVENT_NAME") != "pull_request":
                    raise
                print(f"::warning::NASA {key} unavailable ({exc}). Packaging generated assets without demo observations.")
                return
        if len(payload)>16*1024*1024:
            raise ValueError("observation exceeds download budget")
        with Image.open(BytesIO(payload)) as image:
            image=image.convert("L")
            w,h=image.size
            # Browse images: choose a central or off-sunspot patch, not a map of the full sphere.
            if key=="hmi": cx,cy=w//2,h//2
            else: cx,cy=int(w*.66),int(h*.36)
            # Use the largest safe square around the chosen center, retaining up
            # to 1024 source samples per side instead of reducing every crop to 512.
            extent=min(min(w,h)//2,2*min(cx,w-cx,cy,h-cy))
            extent=max(2,extent//2*2)
            patch=image.crop((cx-extent//2,cy-extent//2,cx+extent//2,cy+extent//2)).resize((1024,1024),Image.Resampling.LANCZOS)
            data=np.asarray(patch,dtype=np.float32)
        lo,hi=np.percentile(data,[2,98])
        if hi<=lo: raise ValueError("flat observation")
        gray=np.clip((data-lo)/(hi-lo),0,1)
        gray=np.concatenate((gray,gray[:,::-1]),axis=1)
        images[key]=np.concatenate((gray,gray[::-1,:]),axis=0)
        metadata[key]={"url":url,"credit":credit,"date":date,"sha256":hashlib.sha256(payload).hexdigest(),
                       "native_image_px":[w,h],"native_crop_px":[extent,extent],"output_tile_px":[2048,2048],
                       "processing":"grayscale percentile-normalized mirrored crop; interpolation does not create observed detail"}
    rgb=np.stack((images["hinode0"],images["hinode1"],images["hmi"],np.ones_like(images["hmi"])),axis=2).astype(np.float32)
    write_uaf(args.out/"photosphere.uaf",rgb)
    with OpenEXR.File({"compression":OpenEXR.ZIP_COMPRESSION},{"RGBA":rgb}) as exr:
        exr.write(str(args.out/"photosphere.exr"))
    (args.out/"photosphere.json").write_text(json.dumps({"channels":"R/G: two Hinode G-band frames; B: SDO/HMI intensity; A: 1","sources":metadata,
        "warning":"Illustrative intensity detail; crossfade is not a measured continuous time series or other-star observation."},indent=2),encoding="utf-8")

def microtexture(size=4096, seed=2619):
    """Native-resolution periodic synthetic turbulence, not resampled science data.

    Independent seeded lattices are interpolated on the final texel grid.
    The highest lattice is half the output size, retaining a genuine finest
    scale. Periodic indexing makes repeat filtering continuous at tile edges.
    """
    if size < 256 or size > 4096 or size & (size-1):
        raise ValueError("microtexture size must be a power of two, 256..4096")
    rng = np.random.default_rng(seed)
    field = np.zeros((size,size), dtype=np.float32)
    coords = np.arange(size,dtype=np.float32)/size
    for level in range(4, int(np.log2(size))):
        n = 2**level
        grid = rng.random((n,n),dtype=np.float32)-.5
        a = coords*n
        i = a.astype(np.int32)
        j = (i+1)%n
        t = a-i
        t = (t*t*(3-2*t)).astype(np.float32)
        # Keep working arrays bounded by processing 64 output rows at a time.
        amplitude = np.float32(.80**(level-4))
        for first in range(0,size,64):
            last = min(size,first+64)
            a0 = grid[i[first:last,None],i[None,:]]
            a1 = grid[i[first:last,None],j[None,:]]
            b0 = grid[j[first:last,None],i[None,:]]
            b1 = grid[j[first:last,None],j[None,:]]
            top = a0+(a1-a0)*t[None,:]
            bottom = b0+(b1-b0)*t[None,:]
            field[first:last] += amplitude*(top+(bottom-top)*t[first:last,None])
    # Moderate contrast with deterministic nonlinear compression, no blur/upscale.
    return np.rint(255*np.clip(.5+.43*np.tanh(field*2.2),0,1)).astype(np.uint8)

def bake_microtexture(args):
    a = microtexture(args.size,args.seed)
    args.out.parent.mkdir(parents=True,exist_ok=True)
    with args.out.open("wb") as stream:
        stream.write(struct.pack("<4sII",b"UAG1",args.size,args.size))
        stream.write(a.tobytes())
    args.out.with_suffix(".json").write_text(json.dumps({
        "synthetic":True,"size":[args.size,args.size],"seed":args.seed,
        "max_lattice":args.size//2,"format":"UAG1 linear grayscale",
        "method":"independent periodic multiscale lattice turbulence; no observational resolution claim"
    },indent=2),encoding="utf-8")
    print(f"Native synthetic microtexture: {args.size}x{args.size}, {a.nbytes} bytes")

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
    cfg=ocio.Config.CreateFromBuiltinConfig('cg-config-latest') if str(args.config)=='builtin' else ocio.Config.CreateFromFile(str(args.config))
    display=args.display or cfg.getDefaultDisplay()
    view=args.view or cfg.getDefaultView(display)
    processor=cfg.getProcessor(args.input_space,display,view,ocio.TRANSFORM_DIR_FORWARD).getDefaultCPUProcessor()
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
    args.out.with_suffix(".json").write_text(json.dumps({"input":args.input_space,"display":display,"view":view,"shaper":"log2(1+x), 0..16","config_sha256":hashlib.sha256(cfg.serialize().encode()).hexdigest()},indent=2))

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    sub=parser.add_subparsers(dest="command",required=True)
    p=sub.add_parser("observation");p.add_argument("fits",type=Path);p.add_argument("--hdu",type=int,default=0);p.add_argument("--crop",type=int,nargs=4);p.add_argument("--instrument",choices=["SDO/HMI","Hinode/SOT"],required=True);p.add_argument("--source",required=True);p.add_argument("--credit",required=True);p.add_argument("--out",type=Path,required=True);p.set_defaults(run=observation)
    p=sub.add_parser("exr");p.add_argument("exr",type=Path);p.add_argument("--out",type=Path,required=True);p.set_defaults(run=exr_import)
    p=sub.add_parser("ocio");p.add_argument("config",type=Path);p.add_argument("--input-space",required=True);p.add_argument("--display");p.add_argument("--view");p.add_argument("--out",type=Path,required=True);p.set_defaults(run=lut)
    p=sub.add_parser('demo-observations');p.add_argument('--out',type=Path,required=True);p.set_defaults(run=demo_observations)
    p=sub.add_parser("microtexture");p.add_argument("--out",type=Path,required=True);p.add_argument("--size",type=int,default=4096);p.add_argument("--seed",type=int,default=2619);p.set_defaults(run=bake_microtexture)
    args=parser.parse_args();args.run(args)
if __name__=="__main__":
    main()
