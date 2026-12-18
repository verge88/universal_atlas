"""JPL SBDB bounded live acquisition; retain epoch and heliocentric osculating elements."""
import json, math, urllib.parse, urllib.request
import concurrent.futures
from pathlib import Path
API="https://ssd-api.jpl.nasa.gov/sbdb_query.api"
FIELDS="spkid,pdes,full_name,epoch,a,e,i,om,w,ma,diameter"
DWARFS={"1","134340","136108","136199","136472"}
# JPL SBDB does not consistently publish a diameter for trans-Neptunian dwarfs.
# Use published mean radii as a scale fallback; observed/illustrative maps are separate.
DWARF_RADII_KM={"1":469.7,"134340":1188.3,"136108":798.0,"136199":1163.0,"136472":715.0}
TARGETS=DWARFS|{"2","4","21","243","253","433","2867","4179","25143","101955","162173","216","1620","2063","4769","6489","2100","4486","4660","54509","341843"}
def get(url,params):
    req=urllib.request.Request(url+"?"+urllib.parse.urlencode(params),headers={"User-Agent":"UniversalAtlas/0.10.4"})
    with urllib.request.urlopen(req,timeout=60) as f:return json.load(f)
def convert(row,kind):
    try:
        vals=[float(row[k]) for k in ("epoch","a","e","i","om","w","ma")]
        if not all(map(math.isfinite,vals)) or not 0<vals[1]<=100000 or not 0<=vals[2]<1 or not 0<=vals[3]<=180:return None
        radius=float(row.get("diameter") or 0)/2
        if not math.isfinite(radius) or radius<0:radius=0
        clean=lambda s:str(s).strip().replace("\t"," ").replace("\n"," ").replace("\r"," ")
        designation=clean(row["pdes"]).strip("() ")
        if radius<=0 and designation in DWARF_RADII_KM:radius=DWARF_RADII_KM[designation]
        return ["JPL "+clean(row["spkid"]),clean(row["full_name"]),"dwarf" if designation in DWARFS else kind,*vals,radius]
    except (KeyError,ValueError,TypeError):return None
def main():
    out=Path("build/native-data");out.mkdir(parents=True,exist_ok=True)
    records={}
    for kind,params in [("asteroid",{"sb-kind":"a","sb-ns":"n","sort":"H","limit":2000}),("comet",{"sb-kind":"c","sort":"full_name","limit":300})]:
        try:
            data=get(API,dict(params,fields=FIELDS))
            for vals in data.get("data",[]):
                row=convert(dict(zip(data["fields"],vals)),kind)
                if row:records[row[0]]=row
        except Exception as e:print(kind,e,flush=True)
    def targeted(designation):
        try:
            data=get("https://ssd-api.jpl.nasa.gov/sbdb.api",{"sstr":designation,"phys-par":"1"})
            obj=data["object"];elements={e["name"]:e["value"] for e in data["orbit"]["elements"]}
            row=convert(dict(elements,epoch=data["orbit"]["epoch"],spkid=obj["spkid"],pdes=designation,full_name=obj["fullname"],diameter=next((x["value"] for x in data.get("phys_par",[]) if x["name"]=="diameter"),None)),"dwarf" if designation in DWARFS else "asteroid")
            return row
        except Exception as e:print(designation,e,flush=True)
        return None
    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
        for row in pool.map(targeted, sorted(TARGETS)):
            if row:records[row[0]]=row
    if not records:raise RuntimeError("JPL unavailable; no invented fallback orbits")
    tmp=out/"minor-bodies.tmp";tmp.write_text("UA-MINOR-1\n"+"\n".join("\t".join(map(str,row)) for row in records.values())+"\n",encoding="utf-8");tmp.replace(out/"minor-bodies.tsv")
    print("JPL small bodies validated:",len(records), "dwarfs:",sum(r[2]=="dwarf" for r in records.values()))
if __name__=="__main__":main()
