# Stellar rendering: wind and HDR bloom

The catalog and local-Sun paths share the instanced stellar shader. Resolved stars use an opaque photosphere, additive coronal emission, seeded prominence/ejection arcs and a new optically thin wind shell from 1.28 to 2.4 stellar radii. The wind uses retarded launch time, a spiral-like angular warp and a bounded radial density envelope. Six samples per eligible pixel limit the additional GPU workload. Its contribution blends in at projected radii of 75–180 pixels, and is controlled by the existing corona/halo/activity/animation settings. Safe mode substitutes faint seeded tracers.

The wind is a procedural visualization only; it is not a prediction of stellar mass loss, magnetic fields, real plasma velocity, or particle trajectories. Photometry, radius estimates and physical lighting are unchanged.

HDR bloom now extracts highlights with a soft knee, then constructs three RGBA16F levels at half, quarter and eighth resolution. A normalized 13-tap filter is used at each stage. The weighted bloom is added to the linear scene before tone mapping. If the downsample shader or framebuffer allocation fails, the previous single-pass bloom remains available. Levels are lazy-allocated and released on resize/destruction. The HDR pipeline is shared by planet and selected catalog-star rendering; the separately composited local Sun still uses its direct optical halo to preserve solar scene layering.

Validation: existing stellar tests cover the wind envelope, outward phase and angular twist; offline GLSL validation covers both HDR fragment shaders. Visual checks and GPU timings should be run on real hardware before release.

## Space weather and immersive corona

The high-detail stellar shader evaluates up to 24 deterministic CME particle kernels and faint dipole-invariant coronal bands. The existing Low/Medium/High quality levels choose 4/8/12 coronal integration samples, 4/7/10 wind samples and 8/16/24 particle kernels; automatic quality already responds to frame time. An observer between one and 2.4 stellar radii gets a forward-ray plasma integration even when facing away from the photosphere; inward rays stop at the opaque surface. Compatibility mode retains its simpler external-view tracers, not immersive volume rendering.

Orbital Earth and giant planet shaders use illustrative dipole axes, auroral oval emission and an attenuated, retarded solar activity proxy. Selected magnetized planets display sparse field lines with a compressed dayside and elongated nightside. Effects share the existing stellar corona/activity/animation settings; terrain and path-traced views do not yet include the aurora. This is not a physical MHD, radiation transport, or space-weather forecast model. Catalog data and orbital physics remain unchanged.

Manual flight is guarded against crossings of the selected star's or Sun's opaque photosphere. The orbital Sun stays in the draw list for observers inside the wind shell even when looking away. The existing GPU pixel regression checks that corona emission is visible in an outward-facing inside-shell view.

## Surface aurora and evolution laboratory

Earth's raster terrain sky now integrates a bounded auroral emission layer at roughly 100–300 km with magnetic-latitude curtains, darkness modulation and traveling fine structure. Both advanced and safe sky shaders use the same emission function, with cloud/atmospheric attenuation in the advanced pass. The stellar animation clock also advances in terrain mode. Landed path tracing does not yet include this effect.

Press **8** for the separate illustrative stellar evolution laboratory, **M** to cycle 1/12/28 solar-mass tracks, **Left/Right** to scrub normalized age, **Space** to play/pause the track, **O** to reset, mouse wheel to zoom, **B** to return. The tracks include main sequence, giant/supergiant, white dwarf, core-collapse supernova, expanding clumpy remnant, neutron star/pulsar, or black hole. Sizes on screen are compressed for visibility; the track uses simple piecewise approximations, not a stellar structure or nucleosynthesis calculation. The pulsar includes analytic helical test-particle traces rather than self-consistent charged-particle dynamics. Catalog stars and simulation orbits are never evolved by this mode.

**T** toggles the rotating projected dipole-field map for living stars and neutron-star remnants. The displayed field uses an illustrative dipole magnitude law and is not a measured magnetogram.

## Photographic photosphere upgrade

The visual regression reported in a HIP 26405 screenshot showed a matte blue disk, broad artificial bands, and weak halo. GPU rendering now uses the original MIT WebGL Noise simplex function (upstream blob 0d5858780b7edcededdc2bff9e2c9d4d369fe1ed) plus integer hashing for the moving cellular field. The CPU compatibility renderer uses the vendored FastNoiseLite 1.1.1 header (upstream blob c67f2e5cec4653ebf85e9f19eec2d6ddfd8ca697), OpenSimplex2S and cellular distance differences. Small seeded coordinates, independent 3D warp channels, smoother animation, reduced temperature-dependent contrast and brighter linear display radiance help prevent the stripe-like appearance. Coronal glow and prominence sheaths are strengthened; compatibility mode avoids an unnecessary second tone map when explicitly forced. The native package installs both license notices. These remain synthetic photospheres, not observed surface images; NASA SDO/HMI and Hinode granulation data are reference targets for a future observational texture pipeline.

The optional `--star-animation-test` now exports an additional hot blue star fixture in both GPU and compatibility modes (`native-smoke-hot-star-glsl.png` and `native-smoke-hot-star-compatible.png`), and checks disk brightness, a measurable off-limb halo and bounded central blue-channel contrast. Run on a machine with OpenGL 3.3 to review the actual previews; the regular CI does not guarantee a hardware-rendered image.

## Optional professional graphics asset pipeline

The main executable reads optional UAF1 RGBA32F assets from data/graphics next to the executable. Assets are prepared in a separate toolchain; no native runtime dependency on Python, Vulkan, or VDB is required. Missing/invalid assets preserve the existing procedural/filmic rendering.

* SDO/HMI and Hinode/SOT calibrated FITS intensity crops can be imported with explicit source, instrument and credit. The demo-observations command retrieves two attributed Hinode G-band browse frames from NASA SVS 3412 and a fixed HMI intensity browse image from NASA SDO. These are grayscale detail exemplars (not actual surfaces of other stars); the two frames crossfade illustratively rather than represent an uninterrupted observational time series. Original data are not checked into git.
* OpenEXR 3 reads RGB/RGBA float images and writes the observation material. EXR conversion preserves linear values including values over 1 in the UAF payload; browse image intensity is normalized, not calibrated HDR radiance.
* OpenColorIO generates a 33^3 display LUT sampled in log-shaped scene-linear Rec.709 (0..16). The HDR shader uses it after bloom and exposure; otherwise the original filmic/sRGB display transform is used. Values above 16 clip in this LUT; it is not a full native GPU OCIO implementation.
* OpenVDB generates or imports float density grids; NanoVDB converts and samples them into a 64^3 tiled float atlas. The stellar corona and deep nebula shaders integrate these densities. Sparse VDB traversal on the GPU is not yet implemented; the GPU uses dense atlas sampling.
* Vulkan compute dispatch integrates 6144 dimensionless charged test-particle positions and saves a 24 x 256 float cache, interpolated by the CME shader. This is precomputed trajectory playback, not live Vulkan/OpenGL interop or MHD.
* HDR adds wide veiling glare and faint chromatic spread; triplanar observed detail blends by projected radius. These changes do not alter physical luminosity or orbital physics.

See tools/graphics/README.md and the separate graphics-assets workflow for preparation and verification. Install the generated UAF files in data/graphics beside the executable and restart. The safe renderer ignores advanced assets. Hardware screenshots and GPU timings remain necessary before judging fidelity.

## High-resolution photosphere

The CPU fallback no longer hard-caps resolved disks at 256 pixels: quality-dependent quantized caches reach 384/768/1024. The modern renderer shades native framebuffer pixels and adds independently resolved 84/168/336/672-frequency layers with pixel-footprint/limb fading, a floor on fine scale for giant stars and quality gating. The observation pack now uses a 2048 atlas (actual source crop dimensions are recorded), repeat wrapping and trilinear mipmaps; older packs still load. The HUD reports the selected renderer and material resolution. The change trades CPU update speed and texture memory for detail; visual comparisons and hardware timings are still required.

CPU compatibility now partitions independent geometry/shading rows across up to eight workers, keeps OpenGL on the render thread and uses a 384-pixel preview during camera movement before refining. Optional graphics regression exports close-up previews in both modes and checks the actual high-quality cache size. These tests are not a benchmark; CPU animation remains deliberately slower than modern GLSL.

## Ultra close-up surface detail

The photosphere now uses analytic ray/sphere differentials to determine the local footprint in stellar radii per screen pixel (or CPU cached texel). The earlier disk-radius estimate saturated during near-surface flight. Up to 8192 spatial-frequency units are evaluated (12.2x the earlier 672 limit), with smooth filtering at the limb and no camera-dependent rescaling of the texture. Explicit gradient texture samples avoid undefined mip selection in divergent ray-hit branches. The optional 4096-square synthetic grayscale microtexture adds a 20x repeat-scale layer (10x nominal texel sampling density compared with the 2048 observation atlas at scale 4); it is not a unique 20K image or extra measured solar detail. CPU caches are capped at 384/1024/2048 and reduce animation update rate at large sizes. Real-world FPS and close-up appearance require hardware testing.

## Coherent convection and animated magnetic strands

Surface motion uses bounded tangent deformation in the rotating frame, breathing cellular sites on GLSL, independent fine-scale motion, slow modulation of anchored active regions, and traveling heat modulation. Observational and synthetic microtexture layers follow the local flow with explicit deformed gradients; the 8192-frequency detail budget remains. The CPU path uses FastNoiseLite with analogous local warps. Prominences now have 3D curved centerlines with anchored feet, sway and twist, one to three strands and bidirectional emissive packets. GPU ray-to-segment distance replaces the old plane intersection; a conservative bound skips remote pixels. Segment budgets are 8/12/20 by quality; expanding ejecta retain smooth fade. CPU draws corresponding sampled strands and brightness modulation. Existing pause and speed controls drive all animation. These are illustrative emissive test models, not hydrodynamic or magnetic-field solvers. Optional pixel regression compares off-limb animation and repeated frozen frames; CPU tests verify continuity and footpoint invariants. Hardware timing and appearance require testing.
