"""Fetch licensed, observation-derived globe maps; never generate placeholder photos."""
import argparse
import concurrent.futures
import hashlib
import io
import json
from pathlib import Path
import time
import urllib.request
import urllib.parse
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
MANIFEST = ROOT / "native/engine/assets/planet-textures.json"

def validated(data):
    with Image.open(io.BytesIO(data)) as im:
        if im.format != "JPEG" or im.width < 1024 or im.width != 2 * im.height or im.width > 8192:
            raise ValueError(f"Unexpected map format: {im.format} {im.size}")
        im.load()
        return im.size

def candidates(item):
    filename = item["url"].rsplit("/", 1)[-1]
    stem = Path(filename).stem
    title = "Solarsystemscope_texture_" + stem + ".jpg"
    digest = hashlib.md5(title.encode("utf-8")).hexdigest()
    # Prefer the original publisher, then licensed mirrors; avoid hammering Wikimedia.
    yield item["url"]
    yield item["url"].replace("www.solarsystemscope.com", "cloud.solarsystemscope.com")
    yield "https://upload.wikimedia.org/wikipedia/commons/" + digest[0] + "/" + digest[:2] + "/" + urllib.parse.quote(title)
    if stem.startswith("2k_"):
        yield "https://www.simplespacedata.org/texture/solarsystemscope/" + stem[3:] + "/latest/" + filename

def fetch(item, dest):
    path = dest / item["file"]
    for attempt, url in enumerate(candidates(item)):
        try:
            if path.exists():
                try:
                    data = path.read_bytes()
                    size = validated(data)
                    if size[0] < item.get("required_width", 1024): raise ValueError("map below requested resolution")
                    return {**item, "size": size, "sha256": hashlib.sha256(data).hexdigest()}
                except (OSError, ValueError):
                    path.unlink()
            req = urllib.request.Request(url, headers={"User-Agent": "UniversalAtlas/0.9.4 (CC BY 4.0 planet maps)"})
            with urllib.request.urlopen(req, timeout=30) as response:
                data = response.read(64 * 1024 * 1024 + 1)
            if len(data) > 64 * 1024 * 1024:
                raise ValueError("Map too large")
            size = validated(data)
            if size[0] < item.get("required_width", 1024): raise ValueError("map below requested resolution")
            tmp = path.with_suffix(".tmp")
            tmp.write_bytes(data)
            tmp.replace(path)
            return {**item, "resolved_url": url, "size": size, "sha256": hashlib.sha256(data).hexdigest()}
        except (OSError, ValueError) as exc:
            print(f"{item['file']}: attempt {attempt+1}: {exc}", flush=True)
            time.sleep(.5)
    return {**item, "missing": True}

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", type=Path, default=ROOT / "build/native-data/textures")
    parser.add_argument("--strict", action="store_true")
    parser.add_argument("--ultra", action="store_true", help="fetch optional 8K maps")
    parser.add_argument("--no-earth-ultra", action="store_true", help="legacy switch: omit high-resolution Earth layers from the bundled tier")
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
    if args.ultra:
        manifest["maps"] = [{**item, "url": item["ultra_url"], "required_width": item.get("ultra_min_width",8192)}
                            for item in manifest["maps"] if "ultra_url" in item]
    with concurrent.futures.ThreadPoolExecutor(max_workers=2 if args.ultra else 4) as pool:
        results = list(pool.map(lambda item: fetch(item, args.out), manifest["maps"]))
    manifest["maps"] = results
    extras = []
    if not args.ultra:
        # The release ZIP includes both the lightweight LOD and the best
        # published original maps. The executable never fetches these files.
        ultra_dir = args.out / "ultra"
        ultra_dir.mkdir(exist_ok=True)
        requested = [{**item, "url": item["ultra_url"],
                      "required_width": item.get("ultra_min_width", 8192)}
                     for item in json.loads(MANIFEST.read_text(encoding="utf-8"))["maps"]
                     if "ultra_url" in item and not
                     (args.no_earth_ultra and item["file"].startswith("earth_"))]
        with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
            extras = list(pool.map(lambda item: fetch(item, ultra_dir), requested))
        manifest["bundled_ultra"] = extras
        (ultra_dir / "manifest.json").write_text(json.dumps(
            {"source": manifest["source"], "license": manifest["license"], "maps": extras},
            indent=2), encoding="utf-8")
        for item in extras:
            print(f"Bundled ultra: {item['file']} {item.get('size', 'MISSING')}", flush=True)
            if item.get("missing") and item.get("ultra_optional"):
                print(f"Optional layer {item['file']} unavailable; using packaged base map", flush=True)
    (args.out / "manifest.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    (args.out / "CREDITS.txt").write_text("Planet textures: Solar System Scope (https://www.solarsystemscope.com/textures/). CC BY 4.0: https://creativecommons.org/licenses/by/4.0/. Based on NASA imagery and elevation data; adjusted colors and fictional gap filling. Original JPEGs preserved.\n", encoding="utf-8")
    count = sum(not r.get("missing") for r in results)
    print(f"Planet maps: {count}/{len(results)} validated")
    if args.strict and (any(r.get("missing") and not (args.ultra and r.get("ultra_optional")) for r in results)
                        or any(r.get("missing") and not r.get("ultra_optional") for r in extras)):
        raise SystemExit(1)

if __name__ == "__main__":
    main()
