# Solar system v0.3

Web mode: open solar.html from the atlas. Eight major planets, JPL Table 1, heliocentric mean ecliptic J2000, astronomical units. Earth is represented by the Earth–Moon barycenter. The clock uses UTC as an approximation for TDB, not spacecraft-grade timing. Dates are limited to 1800–2050. Ellipse paths are osculating-style approximations from the fitted elements at the selected date, not integrated trajectories.

Source: https://ssd.jpl.nasa.gov/planets/approx_pos.html
High-precision next step: JPL Horizons / NAIF SPICE kernels, actual Earth and Moon centers, observer and light-time corrections. Native OpenSpace already supplies Solar System objects via its own profile; do not duplicate them with our approximate web positions. The new web controls are not yet integrated with native OpenSpace.

Rendering: distance scale is linear AU; default marker radii are enlarged; choose physical radii to turn enlargement off. Colors are schematic and no surfaces, satellites or rings are implemented in this release.

Tests: Kepler residual, J2000 reference, orbital bounds, date limits, reverse time, orbit closure. These test calculations, not a browser GPU or independent Horizons reference.
