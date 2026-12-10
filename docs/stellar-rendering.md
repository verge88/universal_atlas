# Stellar rendering: wind and HDR bloom

The catalog and local-Sun paths share the instanced stellar shader. Resolved stars use an opaque photosphere, additive coronal emission, seeded prominence/ejection arcs and a new optically thin wind shell from 1.28 to 2.4 stellar radii. The wind uses retarded launch time, a spiral-like angular warp and a bounded radial density envelope. Six samples per eligible pixel limit the additional GPU workload. Its contribution blends in at projected radii of 75–180 pixels, and is controlled by the existing corona/halo/activity/animation settings. Safe mode substitutes faint seeded tracers.

The wind is a procedural visualization only; it is not a prediction of stellar mass loss, magnetic fields, real plasma velocity, or particle trajectories. Photometry, radius estimates and physical lighting are unchanged.

HDR bloom now extracts highlights with a soft knee, then constructs three RGBA16F levels at half, quarter and eighth resolution. A normalized 13-tap filter is used at each stage. The weighted bloom is added to the linear scene before tone mapping. If the downsample shader or framebuffer allocation fails, the previous single-pass bloom remains available. Levels are lazy-allocated and released on resize/destruction. The HDR pipeline is shared by planet and selected catalog-star rendering; the separately composited local Sun still uses its direct optical halo to preserve solar scene layering.

Validation: existing stellar tests cover the wind envelope, outward phase and angular twist; offline GLSL validation covers both HDR fragment shaders. Visual checks and GPU timings should be run on real hardware before release.
