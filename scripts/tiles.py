"""Generate a nested octree manifest and immutable per-node point samples."""
import argparse
import hashlib
import json
import math
import shutil
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
def xyz(obj):
    a,d = map(math.radians, (obj["ra"],obj["dec"]))
    r = obj["distance"]
    return [r*math.cos(d)*math.cos(a),r*math.sin(d),-r*math.cos(d)*math.sin(a)]
def dump(path, value):
    path.write_text(json.dumps(value, ensure_ascii=False, separators=(",",":"), allow_nan=False), encoding="utf-8")
def build(source, output, cap=512, max_depth=18):
    if cap < 1 or max_depth < 0:
        raise ValueError("invalid limits")
    data = json.loads(Path(source).read_text(encoding="utf-8"))
    points = []
    for o in data["objects"]:
        if o["kind"] != "star": continue
        p = xyz(o)
        if not all(map(math.isfinite,p)): raise ValueError("nonfinite coordinate")
        points.append([*p,o["name"],o["id"],o.get("mag"),o.get("bp_rp"),o["source"]])
    if not points: raise ValueError("no stars")
    points.sort(key=lambda p: hashlib.sha256(p[4].encode()).digest())
    extent=max(1,max(abs(v) for p in points for v in p[:3]))*1.000001
    output=Path(output)
    output.mkdir(parents=True,exist_ok=True)
    for old in output.glob("tile-*.json"): old.unlink()
    def node(items, center, half, key, depth):
        sample = items[:cap]
        filename = "tile-"+key+".json"
        dump(output/filename,sample)
        entry=dict(id=key, file=filename, center=center, half=half, total=len(items), count=len(sample), children=[])
        if len(items)<=cap or depth>=max_depth:
            return entry
        buckets=[[] for _ in range(8)]
        for p in items:
            idx=sum((1<<axis) for axis in range(3) if p[axis]>=center[axis])
            buckets[idx].append(p)
        for i,bucket in enumerate(buckets):
            if bucket:
                c=[center[a]+half/2*(1 if i&(1<<a) else -1) for a in range(3)]
                entry["children"].append(node(bucket,c,half/2,key+str(i),depth+1))
        return entry
    root=node(points,[0,0,0],extent,"r",0)
    def coverage(n):
        return sum(map(coverage,n["children"])) if n["children"] else n["count"]
    manifest=dict(version=1,label=data["label"],unit="pc",frame="equatorial; x=RA0, y=north, -z=RA90",
                  source_count=len(points),leaf_coverage=coverage(root),root=root,
                  fields=["x","y","z","name","id","mag","bp_rp","source"],query=data.get("query"))
    dump(output/"manifest.json",manifest)
    print(f"Tiled {len(points)} stars; leaf coverage {manifest['leaf_coverage']}")
    return manifest
if __name__ == "__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--catalog",type=Path,default=ROOT/"site/catalog.json")
    p.add_argument("--output",type=Path,default=ROOT/"site/tiles")
    p.add_argument("--cap",type=int,default=512)
    args=p.parse_args()
    build(args.catalog,args.output,args.cap)
