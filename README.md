# Universal Atlas

## Independent native C++ simulator (primary development)
The new [native engine](native/engine/README.md) is a standalone C++20/OpenGL application. It does not use Electron, JavaScript, OpenSpace, or a browser. Native CI compiles and packages it separately from the legacy web/desktop/OpenSpace targets. Initial features: unified equatorial world, animated scale navigation, native GLSL instancing, octree LOD, optional separate Gaia DR3 layer, camera-relative double precision catalog navigation, solar ephemerides, adaptive procedural GPU terrain with local-meter camera, assisted descent, native atmospheric scattering, clouds, water shading and synthetic volumetric deep-space models and Schwarzschild ray tracing, native clickable HUD, eight-tab settings menu, search, persistent settings and asynchronous terrain generation. This is native v0.9.6, not equivalent to web v0.9.0. See the native workflow for compiled downloads and current test status.

Open-source-style browser-based 3D atlas of observed space, inspired by SpaceEngine (not affiliated).
Real catalog positions, not randomly generated stars. See the app and data pipeline in this repository.

## Run locally
Requires Python 3.11+ and a modern WebGL browser.
```sh
python scripts/catalog.py
python -m http.server 8000 --directory site
```
Open http://localhost:8000. Without downloading catalogs, the application uses a small explicitly marked starter catalog.

## Data and limitations
- HYG v4.1 (David Nash / Astronexus), Hipparcos/Yale/Gliese compilation; derived star data under CC BY-SA 4.0, https://github.com/astronexus/HYG-Database. Unknown/dubious distances excluded.
- NASA Exoplanet Archive PSCompPars, https://exoplanetarchive.ipac.caltech.edu/; planet markers are at host-system positions, not orbital positions.
- Nearby galaxies: curated approximate distances and sky coordinates; see seed data. No claim of complete coverage.
- Equatorial coordinates, Sun-centered distances in parsecs. Logarithmic overview compresses distance; local modes preserve relative Cartesian scale. No relativistic cosmology or planetary terrain in the atlas. A separate Solar System view supports approximate time-dependent planetary positions.
- Planet radii, star sprites and galaxy markers are symbolic, not physical sizes.

## GitHub Actions
CI checks the application and catalog pipeline; a scheduled/manual build downloads source catalogs and prepares a static site artifact. For automatic Pages deployment, set Settings → Pages → Source → GitHub Actions once. Deploy is attempted automatically on main; disabled Pages is reported as a deployment failure, not silently skipped.

This is an initial implementation, not a feature-complete replacement for SpaceEngine.

## Native simulator (experimental)
OpenSpace is the selected native integration target; see [engine decision](docs/engine-decision.md).
Run `python scripts/export_openspace.py` after generating the catalog, or use `--catalog site/seed.json` offline. See [installation](native/openspace/README.md). GitHub Actions produces a separate OpenSpace asset package. For Pages deployment, enable Pages with GitHub Actions as source; ENABLE_PAGES is no longer used. No native runtime validation yet.

## Solar System v0.3
Open `site/solar.html` through the local HTTP server or use the link from the atlas. Eight planets, JPL approximate ephemerides (1800–2050), orbital paths, date selection, forward/reverse time, camera tracking and real/enlarged radii. See [model and limits](docs/solar-system.md). Native OpenSpace integration is unchanged.

## Streaming star atlas v0.4
Run `python scripts/tiles.py` after catalog generation and open stream.html. Optional Gaia DR3 sample: `python -m scripts.gaia --limit 50000`, then `python scripts/tiles.py --catalog build/gaia.json --output site/gaia-tiles`. The separate Gaia Actions workflow builds both catalog layers. See [streaming architecture and limits](docs/streaming.md).

## Procedural worlds v0.5
Open planet.html. Four synthetic world types, reproducible seeds, cube-sphere quadtree terrain, orbit-to-low-altitude zoom, patch-local geometry and selectable detail budget. See [terrain design and limitations](docs/terrain.md). Real catalog objects are not assigned invented surfaces.

## Running the latest build
Download the web artifact (universal-atlas-web-<run>-<attempt>, or universal-atlas-gaia-<run>-<attempt>) from the latest successful run on main. Extract to a new folder. In the directory containing index.html run `python -m http.server 8000`, then open http://localhost:8000. Do not double-click index.html; ES modules and fetch require HTTP. Check the version and short commit displayed in the atlas. build-info.json records the exact CI commit. OpenSpace artifacts are data only, not the web application. Pages publishes the main web build (HYG; Gaia remains separate). For stale Pages, select GitHub Actions in Settings → Pages and re-run Build Universal Atlas on main, then hard refresh. A successful build alone does not prove a successful deployment.

## Planet effects v0.6.0
The procedural world viewer adds approximate single-scattering atmosphere, clouds, optional rings and interactive star direction/color. See [model and limitations](docs/atmospheres.md). These are synthetic illustrations, not observed atmospheres or ephemeris-driven lighting.

## Deep space v0.7.0
Open deep.html for a bounded observed SDSS galaxy map (run `python scripts/galaxies.py` to fetch; seed-only fallback is labeled) and separate synthetic galaxy/nebula models. See [model, sources and limitations](docs/deep-space.md).

## Black holes v0.8.0
Open blackhole.html for experimental Schwarzschild null-geodesic rendering, thin accretion disk, lensing comparison and mass/observer controls. See [physics and limitations](docs/black-holes.md).

## Unified viewer and desktop v0.9.0
Shared view navigation, fullscreen and free-flight controls in the atlas. CI vendors Three.js, exercises the six WebGL views in Chromium and packages the same validated web artifact for Windows, Linux and macOS. See [desktop and browser validation](docs/desktop.md). Unsigned desktop builds, no native engine replacement. Gaia remains a separate artifact.

Native planetary graphics now include experimental linear HDR/PBR shading, filmic tone mapping and photographic settings. See native engine README for limitations.

Native solar bodies automatically render observation-derived globe maps when resolved. Planet maps: Solar System Scope, CC BY 4.0; see native README and data/textures/manifest.json.

Rocky planet approach now links the atlas camera to a local rotating terrain frame and samples mapped surface colors; geometry is still procedural.

Atmospheric orbital shells and optional measured Mars MOLA elevations integrated in native terrain.

Native solar system includes five additional moons and optional measured lunar LOLA topography.

Native photometric lighting: inverse-square stellar flux, single-bounce planetary light, approximate eclipses, luminosity-aware catalog points; high-DPI interface with independent font and UI scale.

Experimental native global path tracing for orbital spheres and local terrain triangles: finite solar disk, shadow rays, multi-bounce diffuse/specular transport, progressive HDR accumulation and terrain BVH. F10 > Lighting. See native README for scope and limitations.

Photographic stellar rendering: magnitude-dependent HDR optical cores/halos, resolved emissive photospheres, temperature-dependent light sources and estimated-radius star approach.

Intel Arc stellar GLSL startup hotfix; use --safe-stars to force compatible star rendering if needed.

Native animated stellar photospheres, coronal loops and persistent F10 Stars controls; Shift+F for close stellar inspection.

native v0.11.1 adds adaptive Solar System contrast: dimmer halo-free catalog background inside 250 AU, smooth fade to 500 AU, and higher-contrast orbit/body labels.


Native Terrain Engine 2.0 (v0.11.1): shared 33x33 grid, R32F height tile atlas, GPU displacement and incremental quadtree refinement. Automatic native builds and ZIP releases target Windows x64 only. See native/engine/README.md.

Virtual surface color tiles: disk-backed 128x128 pages, independent 8–32 MiB GPU atlas, asynchronous reads and parent/global fallback. See native documentation.
