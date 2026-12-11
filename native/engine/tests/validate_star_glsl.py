"""Check embedded GLSL with a standalone compiler, in addition to Mesa runtime."""
from pathlib import Path
import re
import subprocess
import tempfile

source = (Path(__file__).resolve().parents[1] / "src/star_gpu.cpp").read_text(encoding="utf-8")
with tempfile.TemporaryDirectory() as tmp:
    shaders = []
    for name, ext in (("vs", "vert"), ("fs", "frag")):
        match = re.search(r'constexpr const char\* ' + name + r'=R"GLSL\((.*?)\)GLSL";', source, re.S)
        if not match:
            raise RuntimeError(f"Missing embedded {name} shader")
        shader = match.group(1)
        # Some permissive drivers accept redeclarations that Intel GLSL rejects.
        if re.search(r'\b(?:float|vec[234]|int|uint|bool)\s+noise[1234]\s*\(', shader):
            raise RuntimeError("GLSL reserved built-in noise function redeclaration")
        path = Path(tmp) / ("stellar." + ext)
        path.write_text(shader, encoding="utf-8")
        shaders.append(str(path))
    subprocess.run(["glslangValidator", "-l", *shaders], check=True)
    body = (Path(__file__).resolve().parents[1] / "src/body_gpu.cpp").read_text(encoding="utf-8")
    match = re.search(r'constexpr const char\* fs=R"GLSL\((.*?)\)GLSL";', body, re.S)
    if not match:
        raise RuntimeError("Missing planetary aurora shader")
    path = Path(tmp) / "orbital_body.frag"
    path.write_text(match.group(1), encoding="utf-8")
    subprocess.run(["glslangValidator", "-S", "frag", str(path)], check=True)
    tracer = (Path(__file__).resolve().parents[1] / "src/path_gpu.cpp").read_text(encoding="utf-8")
    for name in ("traceFS", "displayFS"):
        match = re.search(r'constexpr const char\* ' + name + r'=R"GLSL\((.*?)\)GLSL";', tracer, re.S)
        if not match:
            raise RuntimeError(f"Missing path shader {name}")
        path = Path(tmp) / (name + ".frag")
        path.write_text(match.group(1), encoding="utf-8")
        subprocess.run(["glslangValidator", "-S", "frag", str(path)], check=True)
    terrain_tracer = (Path(__file__).resolve().parents[1] / "src/terrain_path_gpu.cpp").read_text(encoding="utf-8")
    for name in ("traceFS", "displayFS"):
        match = re.search(r'constexpr const char\* ' + name + r'=R"GLSL\((.*?)\)GLSL";', terrain_tracer, re.S)
        if not match:
            raise RuntimeError(f"Missing terrain path shader {name}")
        path = Path(tmp) / ("terrain_" + name + ".frag")
        path.write_text(match.group(1), encoding="utf-8")
        subprocess.run(["glslangValidator", "-S", "frag", str(path)], check=True)
    temporal = (Path(__file__).resolve().parents[1] / "include/atlas/path_guides.hpp").read_text(encoding="utf-8")
    match = re.search(r'constexpr const char\* temporalFS=R"GLSL\((.*?)\)GLSL";', temporal, re.S)
    if not match:
        raise RuntimeError("Missing temporal shader")
    path = Path(tmp) / "path_temporal.frag"
    path.write_text(match.group(1), encoding="utf-8")
    subprocess.run(["glslangValidator", "-S", "frag", str(path)], check=True)
    deep = (Path(__file__).resolve().parents[1] / "src/deep_gpu.cpp").read_text(encoding="utf-8")
    match = re.search(r'constexpr const char\* evolutionFragment=R"GLSL\((.*?)\)GLSL";', deep, re.S)
    if not match:
        raise RuntimeError("Missing stellar evolution shader")
    path = Path(tmp) / "evolution.frag"
    path.write_text(match.group(1), encoding="utf-8")
    subprocess.run(["glslangValidator", "-S", "frag", str(path)], check=True)
    match = re.search(r'constexpr const char\* fragment=R"GLSL\((.*?)\)GLSL";', deep, re.S)
    if not match:
        raise RuntimeError("Missing deep volume shader")
    path = Path(tmp) / "deep.frag"
    path.write_text(match.group(1), encoding="utf-8")
    subprocess.run(["glslangValidator", "-S", "frag", str(path)], check=True)
    hdr = (Path(__file__).resolve().parents[1] / "src/hdr.cpp").read_text(encoding="utf-8")
    for name in ("post", "downsample"):
        match = re.search(r'constexpr const char\* ' + name + r'=R"GLSL\((.*?)\)GLSL";', hdr, re.S)
        if not match:
            raise RuntimeError(f"Missing HDR shader {name}")
        path = Path(tmp) / (name + ".frag")
        path.write_text(match.group(1), encoding="utf-8")
        subprocess.run(["glslangValidator", "-S", "frag", str(path)], check=True)
print("Stellar, orbital, path and HDR GLSL offline validation passed")
