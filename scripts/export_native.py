"""Export real catalogs to the independent C++ engine's versioned TSV format."""
import argparse
import json
import math
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
HEADER="UA-CATALOG-1\tid\tname\tkind\tra_deg\tdec_deg\tdistance_pc\tsource\tnote\n"
def text(s):
    return str(s).replace("\t"," ").replace("\r"," ").replace("\n"," ")
def _galaxy_duplicate_key(o):
    try:
        ra,dec,z=float(o["ra"]),float(o["dec"]),float(o["z"])
        err=float(o.get("z_error",0.0001) or 0.0001)
    except (KeyError,TypeError,ValueError):
        return None
    if not all(map(math.isfinite,(ra,dec,z,err))) or not (0<=ra<=360 and -90<=dec<=90 and z>=0 and err>=0):
        return None
    a,b=math.radians(ra),math.radians(dec)
    return (math.cos(b)*math.cos(a),math.sin(b),-math.cos(b)*math.sin(a),z,err)

def _same_galaxy(candidate,accepted):
    # Match the 1.5-arcsec nearest-neighbour scale used by the Data Lab crossmatch,
    # and require compatible spectroscopic redshifts to preserve projected pairs.
    radius=1.5/3600*math.pi/180
    cos_limit=math.cos(radius)
    x,y,z,redshift,error=candidate
    cell=radius
    key=(math.floor((x+1)/cell),math.floor((y+1)/cell),math.floor((z+1)/cell))
    for dx in (-1,0,1):
        for dy in (-1,0,1):
            for dz in (-1,0,1):
                for prior in accepted.get((key[0]+dx,key[1]+dy,key[2]+dz),()):
                    dot=x*prior[0]+y*prior[1]+z*prior[2]
                    tolerance=max(0.0005,3*math.hypot(error,prior[4]))
                    if dot>=cos_limit and abs(redshift-prior[3])<=tolerance:
                        return True
    accepted.setdefault(key,[]).append(candidate)
    return False

def export(inputs, output):
    seen=set()
    galaxy_positions={}
    duplicate_galaxies=0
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
                if kind=="galaxy":
                    key=_galaxy_duplicate_key(o)
                    if key is not None and _same_galaxy(key,galaxy_positions):
                        duplicate_galaxies+=1
                        continue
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
                if o.get("parallax_mas") is not None:
                    epoch=o.get("epoch_jyear",o.get("epoch"))
                    note+=f" Parallax: {o['parallax_mas']} mas; S/N: {o.get('parallax_snr')};"
                    if epoch is not None: note+=f" epoch J{epoch};"
                    note+=" distance=1000/parallax."
                for field,tag in (("epoch_jyear","Epoch"),("parallax_mas","Parallax"),
                                  ("parallax_error_mas","ParallaxErr"),("parallax_snr","S/N"),
                                  ("pmra_masyr","PMRA"),("pmdec_masyr","PMDEC"),
                                  ("radial_velocity_kms","RV")):
                    value=o.get(field)
                    if isinstance(value,(int,float)) and math.isfinite(value):note+=f" {tag}={value:.12g};"
                if o.get("astrometry_origin"):note+=f" AstrometryOrigin={text(o['astrometry_origin'])};"
                if "unreliable_astrometry" in o:note+=f" UnreliableAstrometry={str(o['unreliable_astrometry']).lower()};"
                f.write("\t".join(map(text,[id,o["name"],kind,format(ra,".17g"),format(dec,".17g"),format(distance,".17g"),o["source"],note]))+"\n")
                seen.add(id);seen.update(o.get("aliases",[]));counts[kind]+=1
    if not seen:raise ValueError("Empty catalog")
    temp.replace(output)
    print("Native catalog:",counts,"| cross-survey galaxy duplicates removed:",duplicate_galaxies)
    return counts
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--catalog",type=Path,default=ROOT/"site/catalog.json")
    p.add_argument("--galaxies",type=Path)
    p.add_argument("--desi",type=Path,help="DESI DR1 galaxy sample")
    p.add_argument("--gaia",type=Path)
    p.add_argument("--gaia-extra",type=Path,action="append",default=[])
    p.add_argument("--observed",type=Path,action="append",default=[])
    p.add_argument("--output",type=Path,default=ROOT/"build/native-data/catalog.tsv")
    p.add_argument("--skip-galaxy-images", action="store_true")
    a=p.parse_args()
    export([a.catalog]+a.observed+([a.desi] if a.desi else [])+([a.galaxies] if a.galaxies else [])+([a.gaia] if a.gaia else [])+a.gaia_extra,a.output)
    if not a.skip_galaxy_images:
        if __package__:
            from .fetch_galaxy_images import build
        else:
            from fetch_galaxy_images import build
        build(a.output.parent/"galaxy-images", a.galaxies, desi=a.desi)
