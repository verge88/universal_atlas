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
    162173: ("https://data.darts.isas.jaxa.jp/pub/hayabusa2/paper/Watanabe_2019/SHAPE_SFM_49k_v20180804.obj", "Hayabusa2 Ryugu SfM 49k; Watanabe et al. 2019, ISAS/JAXA"),
    216: ("RADAR/216kleopatra.tab.obj", "PDS Kleopatra radar shape"),
    1620: ("RADAR/1620geographos.tab.obj", "PDS Geographos radar shape"),
    2063: ("RADAR/2063bacchus.tab.obj", "PDS Bacchus radar shape"),
    4179: ("RADAR/4179toutatis2.tab.obj", "PDS Toutatis radar shape"),
    4769: ("RADAR/4769castalia.tab.obj", "PDS Castalia radar shape"),
    6489: ("RADAR/6489golevka.tab.obj", "PDS Golevka radar shape"),
    2100: ("obj/a2100rashalom.obj", "PDS Ra-Shalom radar shape"),
    4486: ("obj/a4486mithra.obj", "PDS Mithra radar shape"),
    4660: ("obj/a4660nereus.obj", "PDS Nereus radar shape"),
    54509: ("obj/a54509_yorp.obj", "PDS YORP radar shape"),
    341843: ("obj/a341843_2008ev5.obj", "PDS 2008 EV5 radar shape"),
}
FALLBACKS = {101955: [("bennu/radar/101955bennu.tab.obj", "PDS Nolan et al. Bennu radar shape")],
             25143: [("RADAR/25143itokawa.tab.obj", "PDS Itokawa radar shape")]}

def source_url(relative):
    return relative if relative.startswith("https://") else BASE+relative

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
    mesh = trimesh.Trimesh(vertices=vertices/maximum,faces=mesh.faces,process=True)
    mesh.remove_unreferenced_vertices()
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
    # Retry misses from the origin. Some exported OBJ seams cause a missed
    # outside-in hit even on a closed model. Keep the outermost positive hit.
    bad=np.flatnonzero(~np.isfinite(radii)|(radii<=.05)|(radii>1.001))
    for start in range(0,len(bad),4096):
        indices=bad[start:start+4096]
        d=dirs[indices]
        loc,ix,_=tracer.intersects_location(np.zeros_like(d),d,multiple_hits=True)
        values=np.einsum("ij,ij->i",loc,d[ix])
        valid=np.isfinite(values)&(values>.05)&(values<=1.001)
        recovered=np.zeros(len(d))
        np.maximum.at(recovered,ix[valid],values[valid])
        radii[indices]=recovered
    missing=np.flatnonzero(~np.isfinite(radii)|(radii<=.05)|(radii>1.001))
    if len(missing):
        # Never silently invent geometry for a substantially incomplete model.
        raise ValueError(f"Incomplete radial surface: {len(missing)}/{len(radii)} invalid rays (initial {len(bad)})")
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
    url=source_url(relative)
    req=urllib.request.Request(url,headers={"User-Agent":"UniversalAtlas scientific shape bundle"})
    with urllib.request.urlopen(req,timeout=40) as response:
        data=response.read(32*1024*1024+1)
    if len(data)>32*1024*1024:
        raise ValueError("Source OBJ exceeds size budget")
    mesh=trimesh.load(io.BytesIO(data),file_type="obj",force="mesh",process=True)
    if not isinstance(mesh,trimesh.Trimesh) or len(mesh.faces)<4:
        # Some archives provide unusual OBJ grouping/material records. Parse
        # only geometric vertices and polygon indices, triangulating faces.
        vertices=[];faces=[]
        for line in data.decode("utf-8-sig",errors="strict").splitlines():
            tokens=line.strip().split()
            if not tokens:continue
            if tokens[0]=="v" and len(tokens)>=4:
                vertices.append([float(x) for x in tokens[1:4]])
            elif tokens[0]=="f" and len(tokens)>=4:
                indices=[int(x.split("/")[0]) for x in tokens[1:] if not x.startswith("#")]
                indices=[i-1 if i>0 else len(vertices)+i for i in indices]
                faces.extend([indices[0],indices[j],indices[j+1]] for j in range(1,len(indices)-1))
        if not vertices or not faces or np.min(faces)<0 or np.max(faces)>=len(vertices):
            raise ValueError("Invalid OBJ geometry")
        mesh=trimesh.Trimesh(vertices=vertices,faces=faces,process=True)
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
        errors=[]
        for candidate in [entry,*FALLBACKS.get(number,[])]:
            try:
                records.append(fetch(number,candidate,args.out))
                break
            except Exception as exc:
                errors.append(dict(url=source_url(candidate[0]),reason=str(exc)))
                print(f"Shape {number} source {candidate[0]} unavailable: {exc}",flush=True)
        else:
            for ext in (".png",".txt"):
                (args.out/f"{number}{ext}").unlink(missing_ok=True)
            records.append(dict(designation=number,source=source_url(entry[0]),credit=entry[1],missing=True,fallback="approximate profile",errors=errors))
    (args.out/"manifest.json").write_text(json.dumps(records,indent=2),encoding="utf-8")
    (args.out/"CREDITS.txt").write_text("NASA PDS / JAXA DARTS; see manifest for source-specific attribution.\n"+"\n".join(f"{r['designation']}: {r['credit']}; {r['source']}" for r in records)+"\n",encoding="utf-8")
if __name__=="__main__":
    main()
