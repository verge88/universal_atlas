"""Convert sorted Gaia DR4 TAP CSV shards into bounded, spatially streamable 3-D pages.

All valid angular records are retained in compressed sidecars. Only positive
parallaxes with parallax/error >= 10 and distances <= 100 kpc become 3-D
positions. Input files must be sorted by numeric source_id (Gaia source_id
encodes nested HEALPix); the app performs no network access at launch.
"""
import argparse
import csv
import gzip
import json
import math
import re
from pathlib import Path

HEADER="UA-CATALOG-1\tid\tname\tkind\tra_deg\tdec_deg\tdistance_pc\tsource\tnote\n"
INDEX="UA-GAIA-PAGES-2\tDR4"

def finite(value):
    try:
        result=float(value)
        return result if math.isfinite(result) else None
    except (TypeError,ValueError):
        return None

def safe(value):
    return str(value).replace("\t"," ").replace("\r"," ").replace("\n"," ").strip()

def open_rows(path):
    return gzip.open(path,"rt",encoding="utf-8-sig",newline="") if path.name.endswith(".gz") else path.open("r",encoding="utf-8-sig",newline="")

def convert_row(row):
    sid=safe(row.get("source_id",""))
    designation=safe(row.get("designation","")) or "Gaia DR4 "+sid
    ra,dec=finite(row.get("ra")),finite(row.get("dec"))
    if not sid.isdigit() or not designation.startswith("Gaia DR4 "): return None
    if ra is None or dec is None or not 0<=ra<=360 or not -90<=dec<=90: return None
    parallax,error=finite(row.get("parallax")),finite(row.get("parallax_error"))
    epoch=finite(row.get("ref_epoch"))
    if epoch is None: epoch=2017.5
    if not 1900<=epoch<=2200: return None
    snr=parallax/error if parallax is not None and error is not None and error>0 else None
    distance=1000.0/parallax if parallax is not None and parallax>0 else None
    magnitude=finite(row.get("phot_g_mean_mag"))
    if snr is None or snr<10 or distance is None or not 0<distance<=100_000 or magnitude is None: return None
    ra=ra%360.0;a,b=math.radians(ra),math.radians(dec)
    xyz=(distance*math.cos(b)*math.cos(a),distance*math.sin(b),-distance*math.cos(b)*math.sin(a))
    tags=[f"Epoch={epoch:.10g}",f"Parallax={parallax:.10g}",f"ParallaxErr={error:.10g}",
          f"S/N={snr:.10g}",f"AppMag={magnitude:.10g}"]
    for field,tag in (("bp_rp","BP-RP"),("pmra","PMRA"),("pmdec","PMDEC"),("radial_velocity","RV")):
        value=finite(row.get(field))
        if value is not None: tags.append(f"{tag}={value:.10g}")
    origin=safe(row.get("astrometry_origin",""))
    if origin: tags.append("AstrometryOrigin="+origin)
    unreliable=safe(row.get("unreliable_astrometry",""))
    if unreliable: tags.append("UnreliableAstrometry="+unreliable)
    line="\t".join((designation,designation,"star",f"{ra:.12g}",f"{dec:.12g}",
                    f"{distance:.12g}","ESA Gaia DR4","; ".join(tags)+";"))+"\n"
    return line,xyz

def discover(inputs):
    files=[]
    for item in inputs:
        path=Path(item)
        if path.is_dir():
            files.extend(path.glob("*.csv"));files.extend(path.glob("*.csv.gz"))
        elif path.is_file(): files.append(path)
        else: raise FileNotFoundError(path)
    files=sorted(set(files))
    if not files: raise ValueError("No Gaia DR4 CSV/CSV.GZ input files")
    return files

def build(inputs,out,page_size=50_000):
    if not 100<=page_size<=100_000: raise ValueError("page_size must be 100..100000")
    out=Path(out);out.mkdir(parents=True,exist_ok=True)
    all_pages=[];manifests=[];total_angular=total_3d=0
    for source in discover(inputs):
        stem=re.sub(r"[^A-Za-z0-9_-]+","_",source.name.removesuffix(".csv.gz").removesuffix(".csv"))
        page=[];bounds=[];entries=[];angular_count=three_d=rejected=0;previous_sid=-1
        angular_path=out/(stem+".angular.csv.gz");angular_tmp=angular_path.with_suffix(".tmp")
        with open_rows(source) as stream,gzip.open(angular_tmp,"wt",encoding="utf-8",newline="") as angular:
            reader=csv.DictReader(stream)
            if not reader.fieldnames or not {"source_id","ra","dec","parallax","parallax_error"}.issubset(reader.fieldnames):
                raise ValueError(f"{source}: missing required Gaia DR4 columns")
            writer=csv.DictWriter(angular,fieldnames=reader.fieldnames,extrasaction="ignore");writer.writeheader()
            def flush():
                if not page:return
                name=f"{stem}-{len(entries):04d}.tsv";target=out/name;temporary=target.with_suffix(".tmp")
                temporary.write_text(HEADER+"".join(page),encoding="utf-8");temporary.replace(target)
                lo=[min(p[i] for p in bounds) for i in range(3)];hi=[max(p[i] for p in bounds) for i in range(3)]
                entries.append([name,len(page),*lo,*hi]);page.clear();bounds.clear()
            for row in reader:
                sid=safe(row.get("source_id",""))
                if not sid.isdigit(): rejected+=1;continue
                number=int(sid)
                if number<previous_sid: raise ValueError(f"{source}: rows must be sorted by numeric source_id for HEALPix locality")
                previous_sid=number
                ra,dec=finite(row.get("ra")),finite(row.get("dec"))
                if ra is None or dec is None or not 0<=ra<=360 or not -90<=dec<=90: rejected+=1;continue
                writer.writerow(row);angular_count+=1
                converted=convert_row(row)
                if converted is None: continue
                line,xyz=converted;page.append(line);bounds.append(xyz);three_d+=1
                if len(page)>=page_size: flush()
            flush()
        angular_tmp.replace(angular_path)
        if angular_count==0: raise ValueError(f"{source}: no valid angular records")
        all_pages.extend(entries);total_angular+=angular_count;total_3d+=three_d
        manifests.append({"input":source.name,"angular_sources":angular_count,"three_dimensional_sources":three_d,
                          "rejected":rejected,"angular_sidecar":angular_path.name,"pages":len(entries)})
        index_tmp=out/"index.tmp"
        index_tmp.write_text(INDEX+"\n"+"".join("\t".join(map(str,e))+"\n" for e in all_pages),encoding="utf-8")
        index_tmp.replace(out/"index.tsv")
        print(f"{source.name}: {angular_count} angular, {three_d} 3-D, {len(entries)} pages",flush=True)
    if total_3d==0: raise ValueError("No Gaia DR4 sources with reliable positive parallaxes")
    coverage={"release":"Gaia DR4","source":"ESA Gaia Archive","source_url":"https://gea.esac.esa.int/archive/",
              "credit":"ESA/Gaia/DPAC","distance_method":"inverse parallax, S/N >= 10",
              "reference_epoch":"J2017.5","angular_sources":total_angular,"three_dimensional_sources":total_3d,
              "pages":len(all_pages),"shards":manifests}
    (out/"coverage.json").write_text(json.dumps(coverage,indent=2),encoding="utf-8")
    (out/"manifest.json").write_text(json.dumps(manifests,indent=2),encoding="utf-8")
    (out/"CREDITS.txt").write_text(
        "Gaia DR4: ESA/Gaia/DPAC. Data accessed through the ESA Gaia Archive.\\n"
        "https://gea.esac.esa.int/archive/\\n"
        "3-D distances use inverse parallax only for positive parallaxes with parallax/error >= 10. "
        "All valid angular rows are retained in compressed sidecars. Reference epoch: J2017.5.\\n",encoding="utf-8")
    return coverage

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("inputs",nargs="+",type=Path)
    p.add_argument("--out",type=Path,required=True);p.add_argument("--page-size",type=int,default=50_000)
    a=p.parse_args();build(a.inputs,a.out,a.page_size)
