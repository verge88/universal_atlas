"""Convert archived PDS OBJ surfaces into compact radial maps, not fabricated relief.
Outer radial envelope only; overhangs and cavities behind the first surface are lost.
"""
import argparse
import hashlib
import io
import json
from pathlib import Path
import urllib.request
import numpy as np
from PIL import Image
import trimesh
from trimesh.ray.ray_pyembree import RayMeshIntersector

BASE = "https://sbn.psi.edu/pds/shape-models/files/"
SOURCES = {
    1: ("ceres/CERES_SPC181019_0128.ICQ.obj", "Dawn Ceres SPC shape model"),
    4: ("vesta/Vesta-256V.obj", "Dawn Vesta shape model"),
    21: ("lutetia/lutetia_003k_cart.obj", "Rosetta Lutetia shape model"),
    433: ("eros/ver64q.tab.obj", "NEAR Shoemaker Gaskell Eros shape model"),
    25143: ("itokawa/ver64q.tab.obj", "Hayabusa Gaskell Itokawa shape model"),
    101955: ("bennu/orex/bennu.orex.obj", "OSIRIS-REx Bennu shape model"),
}
ROOT = Path("build/native-data/minor-shapes")
WIDTH = 512

def radial_map(mesh, width=WIDTH):
    if not isinstance(mesh, trimesh.Trimesh) or len(mesh.faces)<4:
        raise ValueError("Expected triangle mesh")
    vertices = np.asarray(mesh.vertices, dtype=np.float64)
    if not np.isfinite(vertices).all():
        raise ValueError("Nonfinite mesh")
    # Standard PDS body-fixed z north -> engine y north, x preserved.
    # Do not silently recenter or distort the source shape.
    vertices = vertices[:, [0,2,1]] * np.array([1.,1.,-1.])
    maximum = float(np.linalg.norm(vertices,axis=1).max())
    if not np.isfinite(maximum) or maximum<=0:
        raise ValueError("Invalid source radius")
    mesh = trimesh.Trimesh(vertices=vertices/maximum,faces=mesh.faces,process=False)
    h=width//2
    lon = (.5-(np.arange(width)+.5)/width)*2*np.pi
    lat = (.5-(np.arange(h)+.5)/h)*np.pi
    lon,lat=np.meshgrid(lon,lat)
    dirs=np.stack([np.cos(lat)*np.cos(lon),np.sin(lat),np.cos(lat)*np.sin(lon)],axis=-1).reshape(-1,3)
    tracer=RayMeshIntersector(mesh)
    radii=np.zeros(len(dirs),dtype=np.float64)
    for start in range(0,len(dirs),8192):
        d=dirs[start:start+8192]
        loc,ix,_=tracer.intersects_location(d*1.1,-d,multiple_hits=False)
        radii[start+ix]=np.einsum("ij,ij->i",loc,d[ix])
    if not np.isfinite(radii).all() or radii.min()<=.05 or radii.max()>1.001:
        raise ValueError("Model is not a complete radial surface about its origin")
    r=radii.reshape(h,width)
    weights=np.cos(lat)
    equivalent=float((np.sum(r**3*weights)/np.sum(weights))**(1./3.))
    # Add a small conservative margin; the shader's bounding sphere is unit size.
    bound=1.002/equivalent
    if not 1.0<=bound<=5.0:
        raise ValueError("Unexpected radial bound")
    encoded=np.rint(np.clip(r/1.002,0,1)*65535).astype(np.uint16)
    rgb=np.zeros((h,width,3),dtype=np.uint8)
    rgb[...,0]=encoded>>8
    rgb[...,1]=encoded&255
    return rgb,bound

def fetch(number, entry, root):
    relative,credit=entry
    url=BASE+relative
    req=urllib.request.Request(url,headers={"User-Agent":"UniversalAtlas scientific shape bundle"})
    with urllib.request.urlopen(req,timeout=40) as response:
        data=response.read(32*1024*1024+1)
    if len(data)>32*1024*1024:
        raise ValueError("Source OBJ exceeds size budget")
    mesh=trimesh.load(io.BytesIO(data),file_type="obj",force="mesh",process=False)
    rgb,bound=radial_map(mesh)
    png=root/f"{number}.png"
    tmp=root/f"{number}.tmp.png"
    Image.fromarray(rgb).save(tmp)
    tmp.replace(png)
    header=root/f"{number}.txt"
    header_tmp=header.with_suffix(".tmp")
    header_tmp.write_text(f"UA-RADIAL-1 {bound:.9f} {WIDTH} {WIDTH//2}\n",encoding="ascii")
    header_tmp.replace(header)
    rec=dict(designation=number,source=url,credit=credit,source_sha256=hashlib.sha256(data).hexdigest(),
             sha256=hashlib.sha256(png.read_bytes()).hexdigest(),bound=bound,width=WIDTH,height=WIDTH//2,
             representation="outer radial envelope; z-up source assumed")
    print(f"Observed shape {number}: {len(mesh.faces)} source triangles, bound {bound:.3f}",flush=True)
    return rec

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out",type=Path,default=ROOT)
    args=parser.parse_args()
    args.out.mkdir(parents=True,exist_ok=True)
    records=[]
    for number,entry in SOURCES.items():
        try:
            records.append(fetch(number,entry,args.out))
        except Exception as exc:
            for ext in (".png",".txt"):
                (args.out/f"{number}{ext}").unlink(missing_ok=True)
            print(f"Shape {number} unavailable: {exc}",flush=True)
            records.append(dict(designation=number,source=BASE+entry[0],credit=entry[1],missing=True,fallback="approximate profile"))
    (args.out/"manifest.json").write_text(json.dumps(records,indent=2),encoding="utf-8")
    (args.out/"CREDITS.txt").write_text("NASA Planetary Data System Small Bodies Node, https://sbn.psi.edu/pds/archive/asteroids.html\n"+"\n".join(f"{n}: {credit}; {BASE+url}" for n,(url,credit) in SOURCES.items())+"\n",encoding="utf-8")
if __name__=="__main__":
    main()
