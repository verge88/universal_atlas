"""Build bordered cube-sphere virtual color pages from existing equirectangular maps.
No new observed detail is invented. Input credit/license remains with original maps.
"""
import argparse
import math
from pathlib import Path
import numpy as np
from PIL import Image

RES=128
SIDE=RES+2
MAPS=("mercury","venus_surface","venus_atmosphere","earth_daymap","mars","jupiter","saturn","uranus","neptune","moon","io","europa","ganymede","callisto","enceladus")
NORMAL=np.array([(1,0,0),(-1,0,0),(0,1,0),(0,-1,0),(0,0,1),(0,0,-1)],dtype=np.float64)
U=np.array([(0,0,-1),(0,0,1),(1,0,0),(1,0,0),(1,0,0),(-1,0,0)],dtype=np.float64)
V=np.array([(0,1,0),(0,1,0),(0,0,-1),(0,0,1),(0,1,0),(0,1,0)],dtype=np.float64)
OFFSETS=(np.arange(SIDE,dtype=np.float64)-.5)/RES

def tiles(depth):
    layer=[(face,-1.,-1.,2.,face+1) for face in range(6)]
    for level in range(depth+1):
        yield level,layer
        if level<depth:
            layer=[(face,u+(q&1)*size/2,v+(q>>1)*size/2,size/2,(ident<<3)|(q+1))
                   for face,u,v,size,ident in layer for q in range(4)]

def sample_page(src,tile,longitude_shift=0.):
    face,u,v,size,_=tile
    a,b=np.meshgrid(u+size*OFFSETS,v+size*OFFSETS)
    p=NORMAL[face]+a[...,None]*U[face]+b[...,None]*V[face]
    p/=np.linalg.norm(p,axis=-1,keepdims=True)
    h,w,_=src.shape
    x=np.mod(.5-np.arctan2(p[...,2],p[...,0])/(2*math.pi)+longitude_shift,1.)*w-.5
    y=np.clip((.5-np.arcsin(np.clip(p[...,1],-1,1))/math.pi)*h-.5,0,h-1)
    ix=np.floor(x).astype(np.int32);iy=np.floor(y).astype(np.int32)
    fx=(x-ix)[...,None];fy=(y-iy)[...,None]
    x0=ix%w;x1=(ix+1)%w;y1=np.minimum(iy+1,h-1)
    c=(src[iy,x0]*(1-fx)+src[iy,x1]*fx)*(1-fy)+(src[y1,x0]*(1-fx)+src[y1,x1]*fx)*fy
    rgba=np.empty((SIDE,SIDE,4),dtype=np.uint8)
    rgba[...,:3]=np.clip(np.rint(c),0,255).astype(np.uint8)
    rgba[...,3]=255
    return rgba

def build(source,out,max_depth=4):
    # The explicit dimension bound below allows intentional large local maps.
    Image.MAX_IMAGE_PIXELS = 32768 * 16384
    with Image.open(source) as im:
        w,h=im.size
        if w<256 or h<128 or w>32768 or abs(w/h-2)>0.05:
            raise ValueError(f"{source}: expected 2:1 equirectangular map, at most 32768 wide")
        im=im.convert("RGB")
        # No page subdivision beyond the approximate native equatorial texel density.
        depth=max(0,min(max_depth,int(math.floor(math.log2(w/(4*RES))))))
        out.mkdir(parents=True,exist_ok=True)
        index=out/"index.txt"
        index.unlink(missing_ok=True)
        count=0
        for level,layer in tiles(depth):
            target_w=min(w,4*RES*(2**level));target_h=min(h,target_w//2)
            mip=np.asarray(im.resize((target_w,target_h),Image.Resampling.BOX),dtype=np.uint8)
            for tile in layer:
                path=out/f"{tile[-1]}.rgba"
                tmp=path.with_suffix(".tmp")
                tmp.write_bytes(sample_page(mip,tile).tobytes())
                tmp.replace(path)
                count+=1
        tmp=out/"index.tmp"
        tmp.write_text(f"UA-COLOR-1 {depth} {w} {h}\n",encoding="ascii")
        tmp.replace(index)
        print(f"{source.name}: {count} color pages, LOD 0..{depth}, source {w}x{h}",flush=True)
        return count

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--textures",type=Path,default=Path("build/native-data/textures"))
    p.add_argument("--out",type=Path,default=Path("build/native-data/surface-pages"))
    p.add_argument("--max-depth",type=int,default=4,choices=range(7))
    p.add_argument("--body",choices=MAPS,help="build only one body; depth 6 may need about 2.1 GiB per body")
    args=p.parse_args()
    count=0
    for name in ((args.body,) if args.body else MAPS):
        src=args.textures/(name+".jpg")
        ultra=args.textures/"ultra"/(name+".jpg")
        if ultra.is_file():src=ultra
        if src.is_file():count+=build(src,args.out/name,args.max_depth)
    if not count:raise SystemExit("No source maps; cannot generate pages")
    print(f"Virtual color pages complete: {count} pages",flush=True)

if __name__=="__main__":main()
