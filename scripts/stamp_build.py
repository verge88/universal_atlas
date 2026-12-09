"""Validate and label the exact site that is uploaded, not the source tree."""
import json
import os
import re
from pathlib import Path
from datetime import datetime, timezone
ROOT=Path(__file__).resolve().parents[1]
def main():
    site=ROOT/"site"
    version=(ROOT/"VERSION").read_text().strip()
    if not re.fullmatch(r"\d+\.\d+\.\d+",version):
        raise ValueError("Invalid version")
    required=["index.html","app.js","solar.html","solar.js","stream.html","stream.js","planet.html","planet.js","terrain.mjs","atmosphere.mjs","planet-effects.js","deep.html","deep.js","deep-space.mjs","blackhole.html","blackhole.js","relativity.mjs","navigation.js","navigation.css","flight.mjs","catalog.json","tiles/manifest.json"]
    for path in required:
        if not (site/path).is_file():
            raise FileNotFoundError(path)
    sha=os.environ.get("GITHUB_SHA","local")
    run=os.environ.get("GITHUB_RUN_ID","local")
    data={"version":version,"commit":sha,"run":run,"built_utc":datetime.now(timezone.utc).isoformat(),"gaia":(site/"gaia-tiles/manifest.json").is_file(),"sdss":(site/"galaxies.json").is_file()}
    (site/"build-info.json").write_text(json.dumps(data,indent=2),encoding="utf-8")
    (site/".nojekyll").touch()
    print("Validated Universal Atlas "+version+" / "+sha)
    summary=os.environ.get("GITHUB_STEP_SUMMARY")
    if summary:
        with open(summary,"a",encoding="utf-8") as f:
            f.write(f"\n## Universal Atlas {version}\nCommit: `{sha}`\n\nGaia included: {data['gaia']}\n\nOpen the downloaded web artifact, not the native OpenSpace data package.\n")
if __name__=="__main__":
    main()
