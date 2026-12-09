# Universal Atlas for OpenSpace

Experimental integration targeting the documented RenderablePointCloud API (OpenSpace 0.22+).
Install OpenSpace from https://www.openspaceproject.com/ and launch its Default profile.
Copy this exported folder (universal_atlas) into the installation's data/assets folder.
In OpenSpace's Lua console run:
```lua
openspace.asset.add("universal_atlas/universal_atlas")
```
Look for Universal Atlas in the Scene panel. Toggle overlapping built-in catalog layers as needed.
Default output uses right-handed J2000 mean ecliptic coordinates, Sun-centered parsecs; an equatorial export is also available.
The manifest records the frame. Verify alignment with built-in stars before scientific use: runtime alignment and rendering have not yet been validated.
Planet rows are at host positions, not individual orbits. Sizes are symbolic. No new procedural surfaces are provided.
This package contains datasets/assets, not an OpenSpace executable. OpenSpace and its data have separate licenses.
HYG derivative data: CC BY-SA 4.0, David Nash/Astronexus (https://github.com/astronexus/HYG-Database).
NASA Exoplanet Archive: https://exoplanetarchive.ipac.caltech.edu/.
Documentation: https://docs.openspaceproject.com/latest/building-content/point-data/point-data.html
