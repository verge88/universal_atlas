# Universal Atlas Native 0.1.0
Independent C++20 engine prototype. Raylib 5.5 provides platform/window/OpenGL drawing only; no browser, Electron, OpenSpace or JS runtime. The engine owns its double-precision coordinates, camera-relative projection, catalog loading, orbital calculations, procedural cube-sphere mesh and native input/HUD.

## Run
Extract the entire native CI artifact; keep data/catalog.tsv beside the executable (data subfolder). Run UniversalAtlas.exe on Windows or ./UniversalAtlas on Linux/macOS (Linux may need chmod +x). macOS builds are unsigned; no notarization, no installer yet. Requires desktop OpenGL and normal OS graphics drivers. Linux packages depend on system X11/GL libraries. English HUD initially.

Controls: 1 solar system, 2 nearby stars, 3 stellar catalog, 4 observed galaxy map, 5 synthetic terrain. WASD/QE translation, right mouse look, wheel speed, Shift boost, slash search, F focus, Home reset, Tab filter, H HUD, F11 fullscreen. Solar: Space start/pause, brackets change time rate, R toggle approximate physical marker sizes. Terrain: RMB orbit, wheel zoom, N new deterministic seed.

## Build
From repository root: python scripts/catalog.py; optionally python scripts/galaxies.py; python scripts/export_native.py --galaxies site/galaxies.json (omit galaxies argument if unavailable). cmake -S native/engine -B build/native -DCMAKE_BUILD_TYPE=Release; cmake --build build/native --config Release; ctest --test-dir build/native -C Release --output-on-failure; cmake --install build/native --config Release --prefix build/native-dist. Copy build/native-data/catalog.tsv to build/native-dist/data/catalog.tsv. A math-only build needs no graphics dependency: -DUA_BUILD_APP=OFF. Full build fetches pinned raylib tag 5.5.

## Science and rendering limits
Stars/exoplanets from HYG/NASA, galaxy spectra from SDSS when available, nearby galaxies from curated seed. Planet markers are host locations. SDSS comoving distances are not physical instantaneous distances. HYG and SDSS selection are incomplete. Gaia layer not yet imported into this native version. No fabricated observed objects. Solar positions use NASA/JPL approximate J2000 ecliptic elements 1800-2050, Earth-Moon barycenter, UTC approximately TDB. Solar and catalog axes/units are separate views, not seamless scale transitions. Catalog projection uses double CPU math then GPU-batched screen primitives; stars have symbolic sizes. Solar markers have a minimum screen radius; not true physical rendering. Terrain is a fixed-resolution GPU cube-sphere mesh with synthetic heights and vertex colors; no adaptive LOD, physical atmosphere, surface collision or landing yet. No n-body dynamics, Kerr renderer, or port of web shader effects yet.

Data attribution: HYG v4.1 David Nash/Astronexus CC BY-SA 4.0, https://github.com/astronexus/HYG-Database; NASA Exoplanet Archive https://exoplanetarchive.ipac.caltech.edu/; JPL https://ssd.jpl.nasa.gov/planets/approx_pos.html; SDSS https://www.sdss4.org/dr17/ (citation https://www.sdss4.org/collaboration/citing-sdss/). Raylib zlib license included. Data and code have separate provenance.

CI: core tests and native compile on all three platforms, full data validation, Linux Xvfb/Mesa smoke renders five modes and captures screenshots. No GPU benchmark or hardware validation, no guarantee of SpaceEngine parity.
