# Galaxy explorer (native)
 
Select a galaxy from the atlas (search with /), then press **6**. The local
galaxy viewer uses parsecs internally for stellar distances and a normalised
coordinate frame for the volume. This is a separate local scene, not yet
a seamless transition from the global atlas.
 
- **WASD/QE**, right mouse and wheel: free flight, view and speed.
- **F**: fly to the selected or nearest generated star; click a nearby star
  to select it. **/** then a numeric ID (0 to population minus one) or the
  displayed GS ID: fly to that star. **O** resets the view, **B** returns.
- **M/N** select a generic morphology or seed, intentionally removing the
  observed image association.
 
The 64-bit population is distributed in weighted cells, then recursively
subdivided into one star per leaf. IDs resolve without allocating billions
of records; nearby stars are streamed under a fixed 2048-star budget.
Star colours, luminosities and radii are synthetic estimates. Distant
procedural points are unresolved visual samples, not an individual census.
 
Nearby galaxy observations use CDS DSS2 colour cutouts; SDSS objects use
DR17 ImgCutout when cached, with independent DESI Legacy Imaging Surveys DR9
cutouts preferred for SDSS/DESI catalog positions. The image is projected into a depth model and
its brightness informs the stellar population. A photograph is a
two-dimensional projection, includes foreground/background contamination,
and cannot recover individual positions or actual three-dimensional dust,
stellar properties or the reverse view. Populations and sizes are approximate.
The renderer does not claim a scientifically exact 3D reconstruction.
 
Native data export caches seven curated images and up to 24 SDSS and 24 DESI images;
failed/unavailable requests retain the procedural model. To download
another batch into the executable's data directory:
 
```sh
python scripts/fetch_galaxy_images.py --catalog site/galaxies.json --offset 24 --limit 24 --output dist/data/galaxy-images
```
 
The cache's sources.json records original URLs and credits. Data sources:
[CDS HiPS2FITS](https://alasky.cds.unistra.fr/hips-image-services/hips2fits),
[SDSS DR17 JPEG images](https://www.sdss4.org/dr17/imaging/jpg-images-on-skyserver/).
The integration retains the existing global SectorStream/GalacticLod, stellar
evolution lab, nebula volume assets, and observed catalogs. The local GS IDs
are independent of existing global sector IDs; the browser viewer and seamless
universe-scale navigation are not modified.

## Galaxy-centred navigation

With procedural universe enabled, select a galaxy and fly to it with F or
manually approach it. Within 2.8 model radii the camera converts to a
normalized galaxy-centred frame, preserving direction, roll, position and
physical speed. Departing beyond 4.2 radii restores atlas coordinates.
B returns to a safe distance outside the local volume; 6 also opens a
selected galaxy directly. The observed-only setting disables automatic
entry into synthetic populations. The generic M/N lab detaches from the atlas.
The image plane is oriented to face the Solar System with projected north
up; the true disk inclination and hidden depth remain unknown. The global
sector stream is retained separately and visual transitions are still hard cuts.

## Local planetary systems

Approaching a virtual star with F or its GS ID acquires a second, host-centred
parsec frame inside 250 AU. The atlas's existing procedural system builder
and planet renderer provide 1–6 illustrative primary planets, possible
companions, moons, belts and comets. Only the currently explored system is
materialized. Page Up/Down or clicking selects a body; F flies to its orbital
position, O frames the system, B leaves the system for the surrounding galaxy.
Positions and orbital parameters are deterministic. These are synthetic systems,
not discoveries. The existing raster orbital planet renderer is used; local
surface landing, planet-fixed time transport, and full global sector ID
unification are not implemented for GS systems yet.

## Landing on virtual planets

Select a solid body in the local star system and press P. From space this
approaches the body, acquires a rotating planet-centred frame in metres and
starts a radial descent to two metres above the modeled ground/water surface.
Manual WASD/QE or wheel cancels descent; O/B commands ascent to 160 radii and
then releases the body frame back to host-centred flight. The local view uses
the existing terrain, atmosphere, hydrology, weather and stellar-light models.
Gas giants do not have a solid landing surface. The body-fixed frame moves
with orbital and rotational time updates. This is a synthetic terrain, not
observed geography. The new path uses the existing raster terrain renderer;
path-traced landing and graphical runtime verification are separate work.

## Star detail overlap

The overview star samples and local physical star stream overlap between
1.15 and 1.65 model radii with a smooth exposure ramp. Any overview ID
already present in the local stream is excluded from that overview draw.
Photographed galaxies keep their integrated image volume and fade in the
local stars. This avoids the previous single-radius star-cloud switch; the
atlas-to-galaxy scene boundary itself still does not cross-fade.

## Resident observed-star overlay

In the Milky Way explorer, resident HYG/Gaia catalog stars are indexed by
position in an implicit k-d tree. The local view adds up to 2048 observed
stars within 250 pc, preserving catalog IDs and properties. Procedural
stars within 2 pc of catalog stars are masked, including direct GS lookup;
that is a conservative model exclusion, not evidence that the volume is
fully observed. Virtual population counts remain the pre-mask model totals.
Selecting an observed star and pressing F (or searching its exact name/ID)
returns to the existing catalog navigation and known exoplanet systems.
The Galactic plane uses the ICRS Galactic pole. The separate paged Gaia
archive, external-galaxy stellar membership, and global PGS/GS identity
unification are not yet integrated. Survey duplicates already present in
the input catalog are not cross-matched by this overlay.

## Dust and stellar detail

The procedural spiral now uses a thinner, clumpy dust layer offset from the
stellar arm ridge, integrated with Beer-Lambert absorption. For observed
cutouts, the original face-on image already contains attenuation: an optional
inferred thin dust component grows only at oblique viewing angles, and is
not a measured 3D dust map. The local stellar renderer inherits the atlas's
animation, photosphere and corona settings. T toggles the modeled dust.

## Image availability and angular scale

CI now tries the CDS HiPS2FITS endpoint for the verified
`CDS/P/DESI-Legacy-Surveys/DR10/color` collection before the direct Legacy
Survey and SDSS services. Validated downloads are cached between builds.
With Pillow installed, blank/flat or undecodable JPEGs are rejected. Each
cutout also stores a physical-to-angular scale alongside its provenance,
so CPU density and GPU texture coordinates share the same approximate
field of view. Actual deprojection and individual foreground-source
segmentation remain unavailable. Existing cutouts without scale metadata
use the legacy unit scale.

## Paged Gaia archive inside the Milky Way

The existing bounded asynchronous Gaia pager now supports a spherical
working set (250 pc, up to 8 pages and 16,384 published sources) instead
of a camera frustum in the Milky Way explorer. Source IDs already in the
resident catalog are omitted from the archive overlay. The same 2 pc
procedural exclusion applies to current archive sources. An observed
archive-only star can be selected/searched in the loaded set and approached
without inventing a planetary system; it is pinned during flight even if
its page leaves the working set. Its pinned position is the selected epoch
snapshot. The archive is still a finite downloaded sample, not the entire
Gaia database; cross-release astrophysical source matching and globally
persistent masks for unloaded pages remain future work.

## Galaxy-qualified navigation addresses

Use the global search field (/) with e.g. `Andromeda (M31)::12345678901`
to enter the specified galaxy and approach its virtual star directly. In the
galaxy view Y copies the selected procedural star's qualified address.
Procedural overview samples are also pickable. This resolves ambiguity
between local GS IDs without changing legacy IDs or system seeds. The
address is deterministic for the same catalog/profile/image dataset;
changes to photo weighting, model versions or masks may change its position
or availability. PGS sector IDs are still separate.

## Intergalactic travel and automatic arrival

External galaxies now have a sorted spatial gateway index. On unselected
free flight, crossing into a galaxy's arrival sphere acquires its local
frame without requiring a click. Explicit star/planet navigation and the
Solar neighbourhood retain their original modes. The Milky Way explorer
still requires explicit selection to avoid disrupting local navigation.
A qualified address now starts an atlas flight to the target galaxy, then
a local flight to the specified virtual star, instead of teleporting to
the galaxy overview. Manual movement cancels the queued second stage.
Arrival tests use the current camera point; a single exceptionally large
manual step can still skip the arrival sphere. The scene boundary is not
yet visually cross-faded.

## External population ownership

Interactive atlas generation no longer creates the separate 256-star
`PG STAR <galaxy>` samples or external `PGS` sectors. External galaxies
use the GS explorer as their single interactive procedural stellar
population, with atlas galaxy markers outside the local frame. This avoids
two inconsistent sets of fictional stars at the same galaxy. The old
external IDs are not migrated to GS coordinates; standalone generator APIs
retain an opt-in compatibility path (default for existing callers).
Milky Way PGS sectors are unchanged, so global/home GS identity is still
not unified. Observed catalog rows are unchanged.

## Manual system arrival

A manual pass through a locally streamed procedural star's 250 AU entry
sphere now acquires its deterministic planetary system without requiring
F or prior selection. A swept segment test protects against crossing the
entire sphere in one frame; guided flights retain their existing target.
The query operates on the bounded visible-local cache, so it cannot detect
all unstreamed stars during an arbitrarily large interstellar jump. The
observer's speed is reduced on entry to preserve local controllability.

## Solar-system regression fix

The solid-terrain selection uses zero for 'no terrain', which previously
collided with the Sun's orbital body ID. The orbital renderer now accepts
only positive body IDs for terrain omission and always renders a visible
unresolved solar photosphere independently of the bloom toggle. The optional
OpenGL regression includes a 21.55 AU view with the old zero sentinel.

## Consistent atlas and galaxy rendering

For the highest-priority resolved galaxy, the global atlas now uses the same
DeepGpu volume, morphology, photograph, physical scale, seed, and sampled
star population as the explorer. The active external galaxy is omitted from
the background catalog in the explorer and its light is composited additively,
so the sky is retained instead of being replaced by the old opaque blue-black
background. Overview stars are dimmed because the volume already represents
integrated light. The old cheap marker remains for very small and secondary
galaxies. This is a shared rendering path rather than a timed screen fade.

## Galaxy picking fixes

The overview uses subdued pickable samples even over survey images; these
are model stars, not identifications of individual photographed sources.
A click selects a stable physical object and shows a cyan screen-space
marker and address. The Z focus and Approach menu now act on the local
selection rather than doing nothing in deep mode. UI clicks are excluded
from scene picking. F with no selection still approaches the nearest star.

The optional orbital OpenGL regression now also captures the same synthetic
elliptical galaxy before/after the atlas hand-off and verifies overview
picking against the deterministic GS population. Captures are emitted as
native-smoke-galaxy-atlas.png and native-smoke-galaxy-local.png.

The galaxy/Sun pixel test is now a separate `--galaxy-regression` command,
so it can run independently from the expensive older orbital test suite.
Version 0.11.7 identifies the regression-fix build in the title and HUD.

Picking now uses the exact submitted overview/local draw lists and recovers
canonical GS positions. Selected procedural targets are pinned in the
working set until deselected, preventing LOD cache turnover from losing
the target during approach. An explicitly pinned target survives a later
archive mask update; it is still identified as synthetic.
