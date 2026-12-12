"""Validate native embedded catalog volume fragment shader."""
from pathlib import Path
import re
import subprocess
import tempfile

source=(Path(__file__).resolve().parents[1]/"src/additional_gpu.cpp").read_text(encoding="utf-8")
match=re.search(r'constexpr const char\* fs=R"GLSL\((.*?)\)GLSL";',source,re.S)
if not match:
    raise RuntimeError("Missing catalog volume shader")
with tempfile.TemporaryDirectory() as directory:
    shader=Path(directory)/"catalog.frag"
    shader.write_text(match.group(1),encoding="utf-8")
    subprocess.run(["glslangValidator",str(shader)],check=True)
print("Catalog volume GLSL validation passed")
