"""Offline validation of both height-displacement variants and original CPU variants."""
from pathlib import Path
import re
import subprocess
import tempfile

source = (Path(__file__).resolve().parents[1] / "src/planet_shaders.cpp").read_text(encoding="utf-8")
def block(name):
    m = re.search(r'constexpr const char\* ' + name + r'=R"GLSL\((.*?)\)GLSL";', source, re.S)
    if not m:
        raise RuntimeError(f"Missing embedded {name}")
    return m.group(1)

with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    for vertex, fragment, name in [
        ("heightVS", "safeFS", "height-safe"),
        ("heightVS", "groundBody", "height-advanced"),
        ("safeVS", "safeFS", "cpu-safe"),
        ("groundVS", "groundBody", "cpu-advanced"),
    ]:
        vs, fs = root/(name+".vert"), root/(name+".frag")
        vs.write_text(block(vertex), encoding="utf-8")
        body = block(fragment)
        if fragment == "groundBody":
            body = "#version 330 core\n" + block("common") + body
        for code in (block(vertex), body):
            if re.search(r'\b(?:float|vec[234])\s+noise[1234]\s*\(', code):
                raise RuntimeError("GLSL reserved built-in noise function redeclaration")
        fs.write_text(body, encoding="utf-8")
        subprocess.run(["glslangValidator", "-l", str(vs), str(fs)], check=True)
    for name in ("skyBody", "safeSky"):
        code = block(name)
        if name == "skyBody":
            code = "#version 330 core\n" + block("common") + code
        path = root / (name + ".frag")
        path.write_text(code, encoding="utf-8")
        subprocess.run(["glslangValidator", "-S", "frag", str(path)], check=True)
# Validate the actual embedded orbital and path shaders as part of the same CI job.
with tempfile.TemporaryDirectory() as tmp:
    for filename, names in (("body_gpu.cpp", ("fs",)), ("path_gpu.cpp", ("traceFS", "displayFS")), ("additional_gpu.cpp", ("fs",)), ("terrain_path_gpu.cpp", ("traceFS", "displayFS")), ("hdr.cpp", ("post", "downsample", "temporalResolve"))):
        code = (Path(__file__).resolve().parents[1] / "src" / filename).read_text(encoding="utf-8")
        for name in names:
            match = re.search(r'constexpr const char\* ' + name + r'=R"GLSL\((.*?)\)GLSL";', code, re.S)
            if not match:
                raise RuntimeError(f"Missing orbital shader {filename}:{name}")
            frag = Path(tmp) / (filename + "-" + name + ".frag")
            frag.write_text(match.group(1), encoding="utf-8")
            subprocess.run(["glslangValidator", "-S", "frag", str(frag)], check=True)
with tempfile.TemporaryDirectory() as tmp:
    code = (Path(__file__).resolve().parents[1] / "src/vegetation_gpu.cpp").read_text(encoding="utf-8")
    shaders = []
    for name, stage in (("vs", "vert"), ("fs", "frag")):
        match = re.search(r'constexpr const char\* ' + name + r'=R"GLSL\((.*?)\)GLSL";', code, re.S)
        if not match:
            raise RuntimeError(f"Missing vegetation shader {name}")
        path = Path(tmp) / ("scatter." + stage)
        path.write_text(match.group(1), encoding="utf-8")
        shaders.append(str(path))
    subprocess.run(["glslangValidator", "-l", *shaders], check=True)
print("Terrain, orbital, path, aurora, vegetation and HDR temporal GLSL validation passed")
