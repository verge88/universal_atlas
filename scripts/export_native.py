"""Export real catalogs to the independent C++ engine's versioned TSV format."""
import argparse
import json
import math
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
HEADER="UA-CATALOG-1\tid\tname\tkind\tra_deg\tdec_deg\tdistance_pc\tsource\tnote\n"
def text(s):
    return str(s).replace("\t"," ").replace("\r"," ").replace("\n"," ")
def export(inputs, output):
    seen=set()
    counts=dict.fromkeys(("star","planet","galaxy","nebula","cluster","galaxy_cluster","quasar","pulsar","black_hole"),0)
    output=Path(output);output.parent.mkdir(parents=True,exist_ok=True)
    temp=output.with_suffix(".tmp")
    with temp.open("w",encoding="utf-8",newline="\n") as f:
        f.write(HEADER)
        for path in inputs:
            for o in json.loads(Path(path).read_text(encoding="utf-8"))["objects"]:
                id=str(o["id"])
                if id in seen or any(alias in seen for alias in o.get("aliases",[])):continue
                kind=o["kind"];ra,dec,distance=map(float,(o["ra"],o["dec"],o["distance"]))
                if kind not in counts or not all(map(math.isfinite,(ra,dec,distance))) or not (0<=ra<=360 and -90<=dec<=90 and distance>=0):
                    raise ValueError(f"Invalid record {id}")
                note=o.get("note","")
                if kind=="star":
                    for field, tag, lo, hi in (("luminosity_solar","Lsun",0,1e8),("color_index","B-V",-.5,3),("mag","AppMag",-30,40),("absolute_magnitude","AbsMag",-30,40),("bp_rp","BP-RP",-1,8)):
                        value=o.get(field)
                        if isinstance(value,(int,float)) and math.isfinite(value) and lo<=value<=hi:
                            note+=f" {tag}={value:.12g};"
                for field,tag,lo,hi in (("extent_pc","ExtentPc",0,1e8),("morphology","Morphology",-6,11)):
                    value=o.get(field)
                    if isinstance(value,(int,float)) and math.isfinite(value) and lo<=value<=hi:
                        note+=f" {tag}={value:.12g};"
                if kind=="planet":
                    for field,tag in (("planet_radius_km","PlanetRadiusKm"),("orbit_au","OrbitAu"),
                        ("period_days","PeriodDays"),("eccentricity","Ecc"),("inclination_deg","InclDeg"),
                        ("host_radius_km","HostRadiusKm"),("host_temperature_k","HostTempK")):
                        value=o.get(field)
                        if isinstance(value,(int,float)) and math.isfinite(value):
                            note+=f" {tag}={value:.12g};"
                if o.get("distance_type"):note+=" Distance convention: "+o["distance_type"]
                if o.get("parallax_mas") is not None:note+=f" Parallax: {o['parallax_mas']} mas; S/N: {o.get('parallax_snr')}; epoch J2016.0; distance=1000/parallax."
                f.write("\t".join(map(text,[id,o["name"],kind,format(ra,".17g"),format(dec,".17g"),format(distance,".17g"),o["source"],note]))+"\n")
                seen.add(id);seen.update(o.get("aliases",[]));counts[kind]+=1
    if not seen:raise ValueError("Empty catalog")
    temp.replace(output)
    print("Native catalog:",counts)
    return counts
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--catalog",type=Path,default=ROOT/"site/catalog.json")
    p.add_argument("--galaxies",type=Path)
    p.add_argument("--gaia",type=Path)
    p.add_argument("--observed",type=Path,action="append",default=[])
    p.add_argument("--output",type=Path,default=ROOT/"build/native-data/catalog.tsv")
    a=p.parse_args()
    export([a.catalog]+a.observed+([a.galaxies] if a.galaxies else [])+([a.gaia] if a.gaia else []),a.output)
