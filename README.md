# Universal Atlas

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
- Equatorial coordinates, Sun-centered distances in parsecs. Logarithmic overview compresses distance; local modes preserve relative Cartesian scale. No relativistic cosmology, planetary terrain or time-dependent ephemerides.
- Planet radii, star sprites and galaxy markers are symbolic, not physical sizes.

## GitHub Actions
CI checks the application and catalog pipeline; a scheduled/manual build downloads source catalogs and prepares a static site artifact. For automatic Pages deployment, set Settings → Pages → Source → GitHub Actions.

This is an initial implementation, not a feature-complete replacement for SpaceEngine.
