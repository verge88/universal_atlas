"""Convert official Gaia DR3 GaiaSource_*.csv.gz shards into bounded local 3-D pages.
All valid angular source rows are retained separately, including no reliable distance.
Run from repository: python scripts/import_gaia_archive.py /path/to/gaia/raw --out dist/data/gaia
No random sample, no fake distances. Original files stay untouched.
"""
import argparse, csv, gzip, math, os, re, json
from pathlib import Path
HEADER="UA-CATALOG-1\tid\tname\tkind\tra_deg\tdec_deg\tdistance_pc\tsource\tnote\n"
INDEX="UA-GAIA-PAGES-1"
FIELDS=("source_id","ra","dec","parallax","parallax_over_error","phot_g_mean_mag","bp_rp","pmra","pmdec","radial_velocity","in_galaxy_candidates","in_qso_candidates")
def finite(s):
    try:
        v=float(s)
        return v if math.isfinite(v) else None
    except (ValueError,TypeError):return None
def records(path):
    with gzip.open(path,"rt",encoding="utf-8",newline="") as f:
        yield from csv.DictReader(line for line in f if not line.startswith("#"))
def convert(path,out,page_size):
    stem=path.name.removesuffix(".csv.gz")
    if not re.fullmatch(r"GaiaSource_[0-9_-]+",stem):raise ValueError("Unexpected Gaia shard name")
    done=out/(stem+".json")
    if done.exists():
        meta=json.loads(done.read_text())
        if meta["page_size"]==page_size and all((out/p[0]).exists() for p in meta["pages"]) and (out/(stem+".angular.csv.gz")).exists():return meta
    entries=[];page=[];n=0;bad=0;valid=0;bounds=[]
    def flush():
        if not page:return
        name=f"{stem}-{len(entries):04d}.tsv"
        p=out/name;tmp=p.with_suffix(".tmp")
        tmp.write_text(HEADER+"".join(page),encoding="utf-8");tmp.replace(p)
        lo=[min(x[i] for x in bounds) for i in range(3)];hi=[max(x[i] for x in bounds) for i in range(3)]
        entries.append([name,len(page),*lo,*hi]);page.clear();bounds.clear()
    angular=out/(stem+".angular.csv.gz");tmp=out/(stem+".angular.tmp")
    with gzip.open(tmp,"wt",encoding="utf-8",newline="") as f:
        writer=csv.writer(f);writer.writerow(FIELDS)
        for row in records(path):
            sid=row.get("source_id","");ra=finite(row.get("ra"));dec=finite(row.get("dec"))
            if not sid.isdigit() or ra is None or dec is None or not 0<=ra<=360 or not -90<=dec<=90:bad+=1;continue
            n+=1;writer.writerow([row.get(k,"") for k in FIELDS])
            p=finite(row.get("parallax"));snr=finite(row.get("parallax_over_error"))
            # Only positive high-significance parallaxes become 3D points.
            if p is None or snr is None or p<=0 or snr<10 or row.get("in_galaxy_candidates","").lower() in ("true","1","t") or row.get("in_qso_candidates","").lower() in ("true","1","t"):continue
            d=1000/p
            if not 0<d<=100000:continue
            note=f"Epoch J2016.0; inverse parallax distance; S/N={snr};"
            for field,key in (("phot_g_mean_mag","AppMag"),("bp_rp","BP-RP")):
                v=finite(row.get(field))
                if v is not None:note+=f" {key}={v};"
            ident="Gaia DR3 "+sid
            page.append("\t".join((ident,ident,"star",str(ra),str(dec),str(d),"ESA Gaia DR3",note))+"\n")
            a,b=math.radians(ra),math.radians(dec);bounds.append((d*math.cos(b)*math.cos(a),d*math.sin(b),-d*math.cos(b)*math.sin(a)))
            valid+=1
            if len(page)>=page_size:flush()
        flush()
    if not n:raise ValueError(f"No sources in {path}")
    tmp.replace(angular)
    meta={"shard":path.name,"sources":n,"rejected":bad,"3d":valid,"page_size":page_size,"pages":entries}
    tmp=done.with_suffix(".tmp");tmp.write_text(json.dumps(meta));tmp.replace(done);return meta
def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("raw",type=Path);p.add_argument("--out",type=Path,required=True);p.add_argument("--page-size",type=int,default=50000)
    a=p.parse_args()
    if not 100<=a.page_size<=100000:raise ValueError("page size 100..100000")
    a.out.mkdir(parents=True,exist_ok=True)
    inputs=sorted(a.raw.glob("GaiaSource_*.csv.gz"))
    if not inputs:raise ValueError("No official GaiaSource CSV gzip shards found")
    for path in inputs:
        meta=convert(path,a.out,a.page_size);print(path.name,meta["sources"],meta["3d"],flush=True)
        # Rebuild index atomically after each completed shard, resumable.
        allmeta=[json.loads(p.read_text()) for p in sorted(a.out.glob("GaiaSource_*.json"))]
        index=a.out/"index.tmp";index.write_text(INDEX+"\n"+"".join("\t".join(map(str,row))+"\n" for m in allmeta for row in m["pages"]));index.replace(a.out/"index.tsv")
        summary={"source":"https://cdn.gea.esac.esa.int/Gaia/gdr3/gaia_source/","credit":"ESA/Gaia/DPAC","shards":len(allmeta),"sources":sum(m["sources"] for m in allmeta),"3d":sum(m["3d"] for m in allmeta),"complete_dr3":sum(m["sources"] for m in allmeta)==1811709771}
        (a.out/"coverage.json").write_text(json.dumps(summary,indent=2))
if __name__=="__main__":main()
