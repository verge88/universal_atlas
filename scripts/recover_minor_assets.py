"""Recover only missing/invalid dwarf maps from a previously verified data artifact."""
import argparse
import hashlib
import json
from pathlib import Path
from verify_minor_bundle import REQUIRED_MAPS, jpeg_dimensions

def records(root):
    p = root / "manifest.json"
    return {r["name"]: r for r in json.loads(p.read_text(encoding="utf-8"))} if p.is_file() else {}

def valid(root, name, record):
    if not record or record.get("missing") or not record.get("sha256"):
        return False
    try:
        data = (root / f"{name}.jpg").read_bytes()
        w, h = jpeg_dimensions(data)
        return w >= 512 and h > 0 and abs(w / h - 2.) <= .02 and hashlib.sha256(data).hexdigest() == record["sha256"]
    except (OSError, ValueError, ZeroDivisionError):
        return False

def recover(previous, current):
    old, new = previous / "minor-textures", current / "minor-textures"
    src, dst = records(old), records(new)
    new.mkdir(parents=True, exist_ok=True)
    for name in REQUIRED_MAPS:
        if valid(new, name, dst.get(name)):
            continue
        if not valid(old, name, src.get(name)):
            print(f"{name}: no valid recovery map")
            continue
        tmp = new / f"{name}.tmp"
        tmp.write_bytes((old / f"{name}.jpg").read_bytes())
        tmp.replace(new / f"{name}.jpg")
        dst[name] = dict(src[name], recovered_from="validated Actions run 48986849479")
        print(f"{name}: recovered previous map with original provenance")
    if dst:
        tmp = new / "manifest.tmp"
        tmp.write_text(json.dumps(list(dst.values()), indent=2), encoding="utf-8")
        tmp.replace(new / "manifest.json")
    credits = old / "CREDITS.txt"
    if credits.is_file():
        target = new / "CREDITS.txt"
        text = target.read_text(encoding="utf-8") if target.is_file() else ""
        extra = credits.read_text(encoding="utf-8")
        if extra not in text:
            target.write_text(text + "\nPrevious verified asset credits:\n" + extra, encoding="utf-8")

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("previous", type=Path)
    p.add_argument("current", type=Path)
    a = p.parse_args()
    recover(a.previous, a.current)
