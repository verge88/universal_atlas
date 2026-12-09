# Engine decision: OpenSpace native + Three.js web

Status: selected for the initial native integration, subject to runtime validation.

OpenSpace is designed for astronomical visualization, large dynamic scene graphs, ephemerides, planetary globe browsing and real datasets. Reusing these facilities is a better starting point for the scientific atlas than implementing them in a generic game engine. Three.js remains the lightweight web catalog viewer. Unreal Engine 5 is a strong alternative for photoreal planetary terrain, but generic large-world support does not eliminate the need for astronomical reference frames. Godot is a flexible open-source alternative; Gaia Sky is a reference for very large catalog streaming.

## Milestones
1. Export observed stars, exoplanet hosts and galaxies to native OpenSpace assets (implemented; runtime verification pending).
2. Validate reference frames against known stars, add automated runtime smoke tests, pin a supported OpenSpace release.
3. Integrate SPICE/Horizons ephemerides and measured planetary textures; support time and target navigation.
4. Introduce spatial catalog tiling and Gaia DR3, galaxy redshift surveys with explicit distance model and provenance.
5. Implement a native procedural terrain extension: cube-sphere quadtree LOD, deterministic seeds, atmospheres, horizon culling, camera-relative local surface coordinates. Mark inferred terrain as synthetic.
6. Profile CPU/GPU, packaging and continuous release builds.

Keep canonical data independent of renderer. Do not mix host positions with actual planet orbital positions, synthetic objects with observed objects, or cosmological distance conventions without metadata.

References:
- https://github.com/OpenSpace/OpenSpace
- https://docs.openspaceproject.com/latest/building-content/point-data/point-data.html
- https://gaiasky.space/
- https://docs.godotengine.org/en/stable/tutorials/physics/large_world_coordinates.html
- https://dev.epicgames.com/documentation/unreal-engine/large-world-coordinates-rendering-in-unreal-engine-5
