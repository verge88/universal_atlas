# Optional advanced graphics pack

Use the GitHub Actions workflow **Advanced graphics assets** (runs on graphics-related PRs, or manual dispatch with observations enabled) or build locally. Copy the resulting data/graphics directory beside UniversalAtlas.exe. Restart the simulator with modern stellar shaders and HDR enabled. The ordinary executable and the safe mode work without this pack.

## Python tools

```sh
python -m pip install -r tools/graphics/requirements.txt
python tools/graphics/test_prepare.py
python tools/graphics/prepare.py demo-observations --out graphics-pack/data/graphics
python tools/graphics/prepare.py ocio builtin --input-space "Linear Rec.709 (sRGB)" --out graphics-pack/data/graphics/display-lut.uaf
```

For calibrated FITS data use the observation subcommand (see --help); select a quiet-Sun continuum intensity HDU, not a magnetogram or EUV image. Data sources: https://sdo.gsfc.nasa.gov/data/dataaccess.php and https://darts.isas.jaxa.jp/missions/hinode/data.html . The demo downloads NASA SVS https://svs.gsfc.nasa.gov/3412/ with credit and a fixed HMI image. No external data are vendored. Keep the generated JSON credits and checksums with the textures. The browse material is not radiometrically calibrated. Use exr --out to convert custom HDR RGBA textures to UAF; expected filenames and dimensions are below. For a custom OCIO config use the config path, correct scene-linear input space and display/view.

## Volume and particle preparation

On Ubuntu 24.04:
```sh
sudo apt install libopenvdb-dev libnanovdb-dev libboost-iostreams-dev libblosc-dev libtbb-dev libvulkan-dev mesa-vulkan-drivers glslang-tools
cmake -S tools/graphics -B build/graphics -DCMAKE_BUILD_TYPE=Release
cmake --build build/graphics --parallel 2
build/graphics/atlas-volume-bake plasma graphics-pack/data/graphics/plasma
build/graphics/atlas-volume-bake nebula graphics-pack/data/graphics/nebula
build/graphics/atlas-particle-bake build/graphics/particles.spv graphics-pack/data/graphics/particles.uaf
```
For a custom OpenVDB density grid append input.vdb and grid name to the volume-bake command. It resamples index-space active bounds to the visual box; preserve the original VDB if physical world coordinates matter. The output includes VDB, NVDB and UAF. Vulkan compute is an offline integration tool; it does not switch the simulator to Vulkan. CI can use software Vulkan (Mesa), so runtime GPU performance is not implied.

| Runtime asset | Meaning |
|---|---|
| photosphere.uaf | RGB observation detail; optional R/G Hinode frames, B HMI |
| plasma.uaf | 512x512 atlas of 64^3 densities |
| nebula.uaf | 512x512 atlas of 64^3 densities |
| particles.uaf | 24x256 precomputed particle positions |
| display-lut.uaf | 1089x33 OCIO display LUT, log-shaped range 0..16 |

All assets are little-endian UAF1 + uint32 width,height + row-major RGBA float32. GPU atlas interpolation preserves linear values. The native loader limits file sizes, validates dimensions and rejects nonfinite samples. Assets are optional. The render path does not directly import EXR/VDB at runtime; preparation tools actually use the upstream libraries. Dependencies remain under their upstream licenses: OpenEXR (BSD-3-Clause), OpenColorIO (BSD-3-Clause), OpenVDB/NanoVDB (MPL-2.0), Vulkan headers/loader (Apache-2.0). See package documentation for transitive licenses. No performance or visual parity with SpaceEngine is asserted.

The current demo atlas is 2048x2048 RGBA32F (64 MiB uncompressed), with native crop dimensions in photosphere.json. Browse frames may have fewer source pixels: interpolation is not new measured detail. The renderer generates mipmaps for the observed material and adds independently band-limited procedural microstructure at close range. The HUD reports `Stars GLSL | obs 2048 px` when the pack loads, or `Stars CPU ... px` in compatibility mode. `obs 0 px` means the optional pack was not loaded. CPU texture caps are 384/768/1024 for low/medium/high; animation updates are slower at large CPU resolutions.

The ultra-detail pack includes `microstructure.uag`, a native 4096x4096 periodic synthetic intensity texture (16 MiB, about 21.3 MiB including mipmaps). Generate it with `python tools/graphics/prepare.py microtexture --size 4096 --out graphics-pack/data/graphics/microstructure.uag`. It has independent lattice levels through 2048, not an upscaled solar photograph. The GLSL renderer samples it at two scales and uses analytic ray footprints; the finest procedural noise reaches 8192 frequency units. The highest tile sampling density is 10x the former observation layer's, not 10x unique observed pixels. HUD shows `GLSL | obs 2048 | micro 4096` when both resources load. Older packs remain usable. Use high quality and disable Compatibility star renderer for the full effect; CPU caps are now 384/1024/2048.
