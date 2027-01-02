# Dynamic actor silhouettes: phase 1 — receiver and actor inventory

Goal: adapt the independently implemented SpiderMan2k2Fix silhouette pipeline
(128x128 coverage, four-texel triangular feather, peak alpha 96/255) to the
different Direct3D7/fixed-point model pipeline of Spider-Man 2001. Retain the
existing native Shadow2 HD path as a fallback, and leave pickup effects alone.

Static findings from the supported local retail executable (SHA-256
0a11a49f3f63d4bb15650f322d654553fc47234b01885b852a058ff074689dea):

- The player class 0x53c464 uses two distinct receiver objects: +0xac0
  is updated by 0x4c2840, which uses four native joint samples, computes
  projected bounds, selects Shadow2, sets color and supplies the quad
  corners to 0x4092c0. +0xac4 is created and oriented by 0x4c2b40 on
  a separate collision-selected surface path. Its descriptor is not
  assumed to be Shadow2.
- Generic CBody shadows are created/deleted by 0x4605a0, controlled
  by +0x46 bit 3, with owner +0xcc. Its caller 0x461142 is inside
  the common list update routine 0x460fc0. The native caller at 0x4554a8..
  0x455501 passes the eight corresponding list heads. The already
  identified active list 0x60dab4 can also temporarily hold bodies.
- The quad constructor 0x408fa0 links exact base-class quads at 0x56eb2c
  (previous +4, next +8, descriptor +0x60). The native quad renderer
  0x4097e0 receives this list through its registration at 0x4081d4.
  The four world-space corners are at +0x10/+0x3c/+0x48/+0x54; color at +0x6c.
- The existing 60 FPS pose interpolation already authenticates the
  renderer's 24-byte per-part matrices, topology table, and pose
  selection at 0x47503d..0x475079. Do NOT re-decode or interpolate
  the pose again, and do not assume the 2002 skinned mesh format.
  The actual geometry capture and per-draw attribution remain to be
  established. A list snapshot alone cannot establish visibility.

Trial: enable Log=1 and retain EnhancedShadows=1, launch the unified
installer with environment SPIDERMAN2K1FIX_SHADOW_ACTOR_TRACE=1.
On the existing render thread, at most 120 samples, once per 60 flips
when a named shadow draw candidate exists and the registry was refreshed
for this completed frame. Validate four exact native code windows.
Read the bounded quad list and owner lists; reject cycles, invalid links,
unreadable memory. Report player main/alternate receivers (including
non-Shadow2 alternate material), generic named shadows separately from
pickups, unclaimed named quads, aliases, incomplete lists, world corners,
actor origin, native color and candidate model-part count. The latter is
resource-table metadata, not proof of actual selected LOD or skinned
geometry. No source/texture/geometry changes. No game files redistributed.
A sample is skipped when there is no eligible named shadow draw: this
does not imply a missing shadow. The environment switch is not persisted.

Test a rooftop, a fight near enemies, then the bank wall/ceiling if
available. Send the log. Next phase: correlate exact native quad submission
with same-presentation actor geometry; establish world-space transforms
and projected triangle coverage, then propose an opt-in visual replacement.

## Phase 2 — native model-part dispatch

Test A on build d6ddecf produced 73 sampled frames. The owner inventory
identified the player (18 candidate model parts), generic actors (15
candidate parts for resource 9), and pickups separately. A vertical receiver
was observed. No list errors or aliases occurred; four named quads were
unclaimed across four samples. The native HD coverage counter showed no
fallback. These measurements do not establish per-actor visibility.

Test B additionally requires SPIDERMAN2K1FIX_SHADOW_GEOMETRY_TRACE=1.
Once the receiver observer is armed on the render thread, authenticate both
mesh dispatch calls and their native target entries. The EBP actor and
EBX logical part are live at 0x475d7e/0x475d95, after native LOD selection
and interpolation. The original cdecl call frame and return PC are retained.
The two targets have different argument orders: (mesh,prepared,matrix,0)
and (mesh,matrix,0,prepared). No modification to the 60 FPS hooks.

On the same sampled flip as phase 1, record bounded owner/part dispatch
counts and correlate to the native receiver ownership. The prepared path
at 0x476d00 uses 16-byte vertex records obtained through prepared +0;
flags at +12 distinguish direct, derived and referenced records. The
alternate 0x478180 path uses packed eight-byte vertex records from mesh
+0x1c. Both use header +2/+6 counts and receive a 4x4 float transform.
Report stream-read coverage and finite-matrix coverage independently,
and aggregate only the translation bounds of the submitted matrix (native
matrix coordinates, not yet authenticated as world coordinates). No full
model geometry, textures, or triangle arrays are written to the log.
Calls can be declined by the inner renderer or culled; neither this
diagnostic nor phase 1 is proof of visibility. Quad attribution, exact
polygon decoding and world-space projection remain future work.

## Phase 3 — private receiver-plane mask and queue provenance

Build 533 (4ef8143), Windows native trace 20261228-001750: 81/81 matched
sample frames, no overflow. All 78 player receiver samples (including
one alternate receiver) matched 18/18 prepared part dispatches, 1161
vertex records and 1980 face records each. Generic actors matched 121
of 174 inventory entries, 15/15 parts and either 205/212 or 465/665
vertices/faces. The 53 unassociated entries are not proof of a missed
render: inventory includes actors outside actual dispatch. Zero stream
or matrix refusals or duplicate parts in matching samples. All selected
geometry used the prepared path; alternate packed path not proven.
HD coverage 80658/80658. Matrix translations are consistent with
actor position divided by 4096; absolute basis and projection still
require runtime coverage validation.

Set ONLY SPIDERMAN2K1FIX_SHADOW_PROJECTION_TRACE=1, with Log=1 and
EnhancedShadows=1. It automatically enables phases 1 and 2. At sampled
flips (unchanged cadence), reconstruct per-owner geometry on the
verified prepared dispatch path. The row-vector float matrix consumes
the native local XYZ; flag 1 exports an ordered vertex (native reverse
slots 999 onward), flag 2 resolves the corresponding export ordinal,
flag 16 requires an unsupported derived vertex and fails closed.
Material +4 is the 56-byte face stream, +0x10 its prepared vertex
count. For four face indices at +12, the native sequence at 0x477937
creates two triangles (0,1,2) and (2,1,3); degenerate triangles are
discarded. Reuse an extra UV-seam index only from the authenticated
source byte and never silently invent missing references. Exclude the
native disabled bit. Validate all native code anchors and bound every
memory read, geometry array, and raster budget.

Project the union of triangles orthogonally to the exact receiver
plane, preserving the original quad size in this test. Gram basis
supports slanted surfaces, but reject significant nonplanarity.
Log unbounded UV extents, clipping/border, coverage, raster work and
feathered alpha sum/peak. The private 128x128 binary union uses a
four-texel triangular feather with 96/255 peak (the maintained
SpiderMan2k2Fix visual policy). No mask data leaves memory. Normal
projection is a provisional direction, not a recovered scene light.
No visible shadow is changed yet.

In the same opt-in, capture the exact ESI base quad at the already
authenticated world-quad FOV submissions without modifying the
existing X correction. Observe the queue cursor before/after the
original 0x508550 submission and correlate new 240-byte records with
eligible actual D3D7 draw calls using frame, index, material and count.
Log per-quad queue submits, draws, first submit after last mesh,
and unmatched draw count. A no-match is not evidence that the object
did not render; this diagnostic does not authorize texture replacement
until queue reuse and order have been established. Ordinary launches
retain the original FOV hook path and unchanged shadows.

## Phase 4 — bounded live silhouette trial

Test C (build 534, c12ff97; log 20261228-052240): 66 sampled
frames, 171 complete/masked projections (60 player, 111 generic),
no failed parts, flags, faces, or raster budget overruns. 170
matched owners each had four queue records submitted/drawn after
mesh capture; one captured generic owner had no matching quad
submission (flip 2399); no unmatched eligible draw records. All
171 masks touched their original receiver edges and had out-of-
bounds triangles, so texture-only replacement would truncate the
animation. Native HD coverage at last report 84020/84020.

Test D: **SPIDERMAN2K1FIX_SHADOW_SILHOUETTES=1** alone, Log=1,
EnhancedShadows=1. The previous projection-only switch is still
diagnostic. Do not persist the visual trial in the INI or merge
until tested. The visual switch captures geometry every render
epoch, with a bounded 32-owner capture, up to 8 silhouette
textures and 1.6 million raster work units per frame (a single
candidate may take its own bounded attempt before refusal).
Relative receiver-plane bounds include the native domain and a
6% margin for the four-texel feather; reject expansion beyond
four times the original span or any nonplanar, clipped, invalid
or incomplete result. No new physical collision surface is
created. Native world receiver is approximated by its affine
plane, so an expanded silhouette may extend past a ledge or
cross a surface seam; verify visually, especially on walls.
Direction remains orthogonal/provisional rather than a recovered
light source.

At 0x4098ae the native world-quad loop starts the four corner
transforms. All ESI accesses in the loop are reads of the quad;
0x40a36c follows +8 to the next original node. Authenticate
both windows, substitute ESI only for a render-thread private
0x84-byte copy after complete geometry, live Shadow2 ownership
and successful texture upload. Retain the original link,
material and color; do not write to the native object. The
existing native submit path, per-vertex depth, clipping,
widescreen correction and blend policy are retained. The known
two submit sites map the private copy back to its exact original
quad; eligible queue draw records authorize one texture binding.
The private 128x128 A8R8G8B8 mask retains the original resource's
RGB, uses peak alpha 96/255 and triangular feather, then restores
the original stage-0 binding after the native draw. Do not replace
pickup or unmatched/alternate material shadows. If preflight,
capture, fit or upload fails, no expanded copy is submitted.
If later bind/state/restore fails, stop expanding further quads;
a previously submitted expanded quad can have a native oval for
the remainder of that render epoch. This is a visual experiment,
not the final production shadow implementation.

Check the first visible silhouettes on the roof, with combat
near enemies, bank wall/ceiling, and at ledges; observe animation,
position, duplicate/fragmented shadows, loss of FPS. Supply a
screenshot and log. No game assets leave the user's runtime.

## Phase 5 — reduce CPU and texture traffic; whole-body route

Build 536 test log 20261228-054739: gameplay timing (resource=1,
context 0x12) reported 81 windows: median 54.08 FPS, minimum
32.27, 30 below 50. Kitty still had a native oval in a 3D movie.
The formerly capped diagnostic inventory did not establish her
mesh path in that movie; do not infer a class-specific fix.

The next trial authenticates the unsplit CBody route at 474724/
474737 (ESI body, logical part zero; bit 1 of body+4 clear).
Only a verified native receiver, correct resource, complete
mesh and existing Shadow2 material may substitute. Packed
geometry is still refused. Non-casters no longer consume the
32-owner pool. Sampled caster reports include class, decoder
path and resource even if not selected by the named inventory.

Preserve mask dimensions, feather, alpha and per-frame cadence.
Use exact scanline coverage and rolling triangular feather sums;
validate the optimized masks against the original implementation.
Reuse a silhouette only when owner, native quad, corners, vertices
and triangle indices exactly match and its texture is not lost.
Skip upload for byte-identical alpha. Record sampled capture,
projection, feather and upload time separately. Frame samples
continue through longer movies; non-expanded queue mapping is
sampled once every 120 flips. Budget and native fallbacks remain.
Repeat the same route and movie at 60 FPS before merging.

## Phase 6 — pickup casters, Black Cat receiver and live FPS

Build 537 log 20261228-060553: resource=1/context=0x12 sample windows
65, median 56.90 FPS, minimum 34.13, 17 below 50 (different route
from build 536). Last visual timing: average capture call 31 us,
projection 846 us, feather 47 us, texture upload 430 us. Direct
whole-body preflight was refused because the 39-byte context exceeded
the signature helper's 32-byte maximum, not because the target
was absent. Verify both contiguous windows (19 + 20 bytes) instead.

The exact native pickup class 53bc5c now participates in the same
geometry/ownership/material rules. Inventory retains its sample and
caster type; keep up to three pickup masks while reserving five
slots for characters and retain the same frame work cap. Excess,
packed, incomplete, unbound, or non-Shadow2 cases retain their native
appearance. A true packed geometry decoder is not implemented yet.
Small triangles use the original pixel predicate rather than the
scanline setup, preserving exact sampled coverage.

Black Cat's original class 53b448/type 0x13f constructor never
enables the generic CBody shadow flag. The optional silhouette
trial authenticates the post-actor-update native shadow gate
461132, the class constructor, floor query and receiver update.
For this exact visible class without a script-owned receiver,
query the native ground below her; temporarily lend the native
update a floor vector and bounded humanoid radius/height, then
restore those fields. The original receiver lifecycle remains
responsible for allocation, updates and cleanup. If the floor
is absent, out of range, or the actor is hidden, an assisted
receiver is removed by the native update. A script-owned receiver
is never seized. The generic mesh capture and material gates still
apply for silhouettes. This is a separate guarded correction for an
otherwise missing caster, not a confirmed visual result; report
SHADOW-BLACKCAT evidence and test the two rooftop 3D cinematics.

The independent [Display] ShowFPS=0/1 option counts successful
3D backbuffer-to-primary presentations over 500 ms intervals,
resets on gaps, and draws one small opaque cached surface top-right.
The text surface is redrawn only as the measured value changes; no
game-backbuffer GetDC. The switch is valid with Log=0 and off by
default. Video/menu presentations do not count.

## Phase 7 — fix 60 FPS hook coexistence (build 538 regression)

The 538 log 20261228-065615 confirms the whole-body hook, successful
pickup masks (class 53bc5c, types 8/11/16), and native Black Cat
receiver creation and 18 decoded parts. It also confirms a real
regression: FPS-OBJECT refused its preflight; FPS-LOGIC was passive
(120 updates in 120 presentations), without the fixed 30 Hz core or
render-only interpolation. The shadow gate had overwritten the last
four bytes of the body-clock site's original 32-byte context
[461116,461136). Relocate the gate to [461136,461140), leaving the
native TEST untouched and maintaining the same two continuations.
No timing hook or timing signature is weakened. Test both
installation orders by comparing native address ranges. Require
FPS-FIXED-LOGIC ACTIVE and FPS-INTERP-LIVE ACTIVE in the next log.

The newly observed unsplit renderer also iterates non-body world
records (class 53bbd0, 583 sampled records interpreted as casters
in 538); their apparent receiver offsets were unrelated to shadows.
Reject all unsplit classes except the authenticated pickup class
before reading the body/receiver structure. This avoids needless
geometry decode and does not change pickup or character masks.
Keep the visual projection unchanged for the regression retest.

## Phase 8 — use Black Cat's original dedicated receiver

Build 539 log 20261228-071104 confirms fixed-60 and visible interpolation
are again active. The doubled shadow is now accounted for: in both
rooftop cinematics the inventory reports one unmatched named Shadow2
quad in addition to the generic receiver introduced by phase 6.
Reverse engineering the original executable confirms Black Cat owns
an independent quad at +0x33c (414f36 allocates/stores it, 414f73
updates its four corners, 413ad5 destroys it). The native quad uses
the same world-quad layout and named Shadow2 material.

Retire the phase 6 supplemental receiver and the body-update patch
entirely, including the floor cast, flag writes, and added allocation.
Authenticate the original class, type, and dedicated receiver
lifecycle with read-only signatures. Use a single ownership resolver
at capture, revalidation, and inventory time; Black Cat's class
selects +0x33c exclusively, never generic +0xcc. Treat the absence of
a native receiver or a failed projection as native fallback, not
permission to create another shadow. No gameplay or timing code is
touched. As with other render replacements, validate the actual
cinematic in game; no appearance change to pickup masks in this phase.

## Phase 9 — a directional silhouette for floating pickups

Build 540: user validated Black Cat; all 20 sampled appearances resolve
a single native receiver with 18/18 decoded parts. Keep the character
projection, receiver ownership and 30/60 Hz clock logic unchanged.

Only the already authenticated pickup class 53bc5c uses light rays
tilted 25 degrees from game-down (+Y), with equal world X/Z components,
on near-horizontal native receiver planes. An upright pickup therefore
has a visible silhouette instead of a thin top-down strip. The ray is
independent of camera and receiver winding; walls and steep slopes
retain orthogonal projection. Fit expansion remains bounded at four
times the native receiver size. An invalid result retains the native
shadow and no second mask or quad is created.

For pickups only, use a five-texel triangular feather and peak alpha 80
(instead of four texels and 96 for characters), with an 8% margin.
This uses a single 128x128 coverage mask and the existing separable
rolling filter, upload/cache and per-frame actor/pickup/work caps.
Cache identity includes the pickup style. SHADOW-PICKUP-STYLE counts
successful regenerated oblique and orthogonal masks and projection
fallbacks independently, not presentations. Native shadow opacity
modulation still applies. These are experimental artistic defaults:
verify the question mark, web and health pickups in game, including
rotation and disappearance on collection, and compare the frame rate
on the same route. No claimed FPS improvement from this change.

## Phase 10 — separate visual activation from diagnostics

Build 541 validated by the user: pickup shadows and animation stability.
The 20261228-074638 log reports 4,908 regenerated oblique pickup masks,
no pickup projection fallback and no visual failure; median gameplay
presentation rate 56.9 FPS across 37 qualifying 120-frame windows.
Build 540's 50.0 FPS median used a different route, so the comparison
is observational, not a controlled benchmark.

The experimental visual mode had accidentally inherited the original
passive inventory's Log=1 requirement. Decouple visual arming from
logging while leaving diagnostic-only modes opt-in. The same ownership,
signature and renderer preflights remain mandatory. At Log=0 omit
sampled inventory, mask reports, draw-accounting probes, raw vertex
classification and capture/project performance timestamps; retain
live queue authorization and cleanup. No log file is required for
rendering. Consolidate the four adjacent prepared-material reads
into one checked header read; decoder validation is unchanged.
Revalidate the live Shadow2 table only for actual candidate casters
after refreshing the named registry once per presentation.

Compare identical gameplay spots, display mode and camera with
ShowFPS=1, FPSLimit=60, Log=0 and silhouettes 1 versus unset
(standard procedural HD shadows). Confirm pickup shapes and Black Cat
remain identical to the validated silhouette build when enabled.
If necessary, repeat with Log=1 and SPIDERMAN2K1FIX_PACING_TRACE=1
for quiet timing windows. These changes do not alter the projection,
feather, mask resolution, upload policy or render pose and animation
clocks. The actual performance gain still requires an in-game test.

## Phase 11 — exact bounded feather

No gameplay benchmark of build 542 has been supplied yet. Keep that
build as the Log=0 comparison reference. In the 541 log the sampled
full feather averaged 64 us per regenerated mask; projection and
texture upload are still larger costs. Do not trade quality for speed.

The visual mask is a union of binary 0/255 texels. Find its actual
nonzero bounding rectangle and expand by the original filter radius.
Only pixels inside that rectangle can have nonzero filtered alpha.
Use the same separable triangular rolling sums, integer normalization
and rounding as the full mask, with zeros elsewhere. Preserve radius
4/peak 96 for actors, radius 5/peak 80 for pickups. Use the existing
full filter when the expanded rectangle exceeds 5/8 of the mask.
No raster, geometry, projection, surface, animation or timing change.
The SHADOW-VISUAL-PERF line reports cropped/full filter counts.

Synthetic comparisons test 160 sparse/random/edge-aligned regions,
empty and full masks, both styles, against the old full filter
byte-for-byte. An interleaved local x87-math host microbenchmark
showed a material improvement for sparse masks (roughly 60-85% less
filter time for 36-64 texel square source bounds), not a whole-game
FPS prediction. An earlier covered-row raster shortcut showed
inconsistent timing and was not retained.

## Phase 12 — bounded texture updates

The last supplied gameplay log (541) averaged about 357 us for the
sampled texture upload path. Builds 542/543 still await a controlled
gameplay comparison. Do not equate bytes written with GPU time.

For an already initialized, non-lost texture with identical RGB,
compare the new alpha with the successfully uploaded alpha. A precise
changed-pixel rectangle includes zeroed old pixels as well as new
coverage. Align its sides outward to four texels and use a partial
DirectDrawSurface7 Lock/Unlock with the same RECT when it covers at
most 75% of the texture. Otherwise use the existing full upload.
Identical alpha and RGB still require no transfer; a new/lost surface
or changed RGB always gets a complete initialization. A partial lock
refusal or invalid descriptor disables partial locks for the session
and retries the full write; an unlock failure retains the existing
safe visual failure path. The whole texture remains byte-identical
to a full update; render pose, projection, feather, UVs and sampling
are unchanged. Microsoft documents rectangle-scoped Lock and matching
Unlock: https://learn.microsoft.com/en-us/windows/win32/api/ddraw/nf-ddraw-idirectdrawsurface7-lock
and https://learn.microsoft.com/en-us/windows/win32/api/ddraw/nf-ddraw-idirectdrawsurface7-unlock

The opt-in silhouette build defaults to the dirty-rectangle path.
SPIDERMAN2K1FIX_SHADOW_UPLOAD=full forces the prior full-upload
behavior for a same-build A/B comparison. SHADOW-TEXTURE-UPLOAD
reports full/partial/refused counters and the total requested texels.
These counters measure writes requested by this fix, not actual GPU
bus traffic. The synthetic test compares complete resulting textures
byte-for-byte, moving silhouettes, old-pixel clearing, RGB changes,
dense/empty masks, 240 random changed regions and padded pitches.
Actual driver compatibility and upload latency require gameplay
validation; retain full mode if any discrepancy is observed.

## Phase 13 — separate player stutter from steep-receiver overflow

Wine tests C/D both used the fixed 30 Hz simulation / 60 FPS presentation
and pacing trace. After the first window C (classic HD shadows) had
4797/4800 intervals in the 15.5–17.8 ms bucket, D (full-upload silhouettes)
3345/3480. Render preparation averaged 8.34 vs 11.16 ms, on different
routes. The visible player stutter was reported for both, so a shadow
performance regression cannot explain every stutter. Neither test had
the detailed fixed-logic/pose census. Pacing trace now opts into those
existing bounded 120-opportunity counters, even with FPSTimingTrace=0,
without enabling the unrelated level/script/save-state diagnostics or
changing the functional interpolation mode. The fixed-logic report also
includes the histogram of native elapsed ticks 0–6.

The reported shadow extending beyond a wall top is not yet isolated
to the expanded receiver (user could not be certain at full speed).
For authenticated player receivers whose normal is within 30 degrees of
horizontal, log SHADOW-WALL-RECEIVER cumulative steep-player/native/
expanded counts and the maximum extra upward extent of the private
quad versus the original quad in native 20.12 units. This is only
receiver-plane metadata, not a measure of wall polygon bounds. Use
SPIDERMAN2K1FIX_SHADOW_WALL_NATIVE=1 with silhouettes enabled to
opt out of replacement for these steep player receivers alone. Other
receivers and pickups remain unchanged. Default visual behavior
remains unchanged. The trial is a diagnostic isolation, not a final
clipping solution; if the native shadow also extends past a wall,
both paths need genuine receiver geometry clipping. Keep the player
near a ledge when comparing and use screenshots or a video if the
transition is too fast.

## Phase I — dynamic wall upper-bound comparison

Keep the camera-affine guard and presentation clock from test H. Test only
the new opt-in SPIDERMAN2K1FIX_SHADOW_WALL_CLIP=1 (unset
SPIDERMAN2K1FIX_SHADOW_WALL_NATIVE). No changes to pose interpolation,
the native receiver material, the projection fit, floor/ceiling shadows,
pickups, or other actors.

For steep player receivers, clip the final feathered alpha above the top
(world Y minimum) of the original native receiver, conservatively including
the linear-filter support and two fixed-point units for corner rounding.
Only the private shadow texture changes. The expanded quad and its
dynamic silhouette remain in use. The clipping uses integer row spans
and is included in the existing sampled feather time. Cached masks
already include the option (constant during the process).
SHADOW-WALL-CLIP counts only newly prepared masks changed and nonzero
texels removed. SHADOW-WALL-RECEIVER still refers to the expanded quad,
not the remaining alpha. The native fallback diagnostic takes precedence
if both switches are enabled.

This is a receiver-top proxy, **not** actual wall polygon clipping.
Static analysis shows 0x4c2840 builds its native receiver from player
joint samples and the attachment plane, so the proxy can truncate a
silhouette even on an uninterrupted wall or fail to match a ledge.
The runtime comparison must check both a long uninterrupted climb and
the crest, with floor/ceiling transitions. Actual collision/render polygon
coverage remains the longer-term solution if the proxy is inadequate.

## S1 — reduce work in crowded scenes

Keep R5, the wall-top guard, receiver ownership and shadow density settings
unchanged. Compare the same camera and fight with silhouettes enabled and
SPIDERMAN2K1FIX_SHADOW_UPLOAD=atlas versus dirty (individual surfaces).
The shared texture is opt-in. Both modes use the revised CPU rasterizer.
Full retains the earlier full-write path (use the lowercase value full).

Each mask still uses 128x128 texels. The rasterizer skips already covered
texels only after charging the original work budget. Capture validates
the part matrix address against the split renderer's current stack frame.
Only the preflighted static queue gets direct header reads. The checked
reader remains available for other cases. Diagnostic vertex classification
and origin bounds are collected on reporting frames only.

In atlas mode the first eligible draw batches three or more outstanding
safe masks into a 512x256 A8R8G8B8 surface. Every write also clears unused
tiles. Each tile must have an empty alpha perimeter for bilinear filtering.
The game vertex arrays stay untouched. A private copy of each eligible
FVF 0x144 fan maps its UVs to the tile. Invalid UVs, unsafe borders,
late updates and small batches use the individual surfaces when needed.
A refused shared surface, transfer or bind turns off batching for the run.
Geometry cache entries, CPU masks, shared tiles and individual texture
contents have independent validity. The draw restores the source binding.

Compare FPS-PACING-WINDOW and FPS-PACING-STAGES after startup. SHADOW-ATLAS
reports cumulative shared uploads, changed masks grouped, draws on each
path, rejected UVs and driver fallback. SHADOW-TEXTURE-UPLOAD still counts
only individual writes. Compare changes in both counters over the same
interval. The shared path can write more bytes while reducing locks.
Check the first fight, pickups, cinematics and wall climbing for artifacts
and verify the performance gain on the actual driver.

## S2 — silhouette preparation

The dynamic path still requires EnhancedShadows=1 and
SPIDERMAN2K1FIX_SHADOW_SILHOUETTES=1. It now selects the S1 atlas by
default. Set SPIDERMAN2K1FIX_SHADOW_UPLOAD=atlas explicitly when reusing
a shell from the dirty comparison. The dirty and full overrides remain
available. Neither override restores the S1 CPU code.

* Read vertices and faces together only when their two validated ranges
  are adjacent. Retry the separate checked reads on failure. Never carry
  part data from an earlier pose. For unsplit items the verified matrix
  stack address can now use the same local copy as split characters.
* Compute integer raster bounds once per fitted vertex. For normalized
  triangles with bounded slopes, step the three intersections in 16.16.
  Use the previous floating-point solver near sample boundaries and for
  ill-conditioned edges. Work caps still charge the original box area.
* Apply the same triangular kernel using integer second differences.
  Vertical filtering processes four columns at a time. Both radii and
  the final rounding stay unchanged. The crop/full counter retains its
  S1 rectangle classification. Both sizes use the streaming filter.
* SHADOW-S2 adds cumulative successful joined reads and cumulative
  microseconds for sampled work only. Use differences between reports
  with the corresponding SHADOW-VISUAL-PERF sample counts. Sampling
  remains one in 120 presentations. Capture includes mesh decoding.
  Upload includes both atlas and individual transfers.

Compare with S1 atlas on the same roof, during the first fight and
in a crowded scene. Check FPS-PACING-STAGES, frame intervals, draw
counts, prepared silhouettes, cache hits, budget limits and refusals.
Confirm pickup rotation, wall tops, moving feet and the single Black Cat
shadow visually. No change to R5, wall clipping, density, the 128x128
mask size or the number of eligible slots.

## S3 — limit shared texture updates

Use the S2 test settings with SPIDERMAN2K1FIX_SHADOW_UPLOAD=atlas (also
the default with silhouettes enabled). Set the value to s2 for the same
build with the previous full atlas writer and draw checks. The individual
dirty and full modes remain available. No change to pose calculation,
mask generation, wall clipping, density, sampling or the three-change
threshold for grouping.

* On the render thread, an unrelated material can exit early only when
  the static queue passed preflight, the registry is current for this
  presentation and a bounded live material read succeeds. All possible
  matches still pass the original checks, including the live binding.
* Track the contents of the last successful shared update separately
  from tiles eligible for drawing. Lock a single rectangle covering
  changed and vacated tiles, rewriting all pixels inside in scanline
  order. Rebuild the entire atlas on creation, loss or RGB change.
  A partial lock refusal or invalid descriptor disables partial locks
  and retries with the full atlas. A failed unlock stops atlas use and
  retains the individual surface fallback.
* SHADOW-S3 reports successful partial and full atlas writes, retries,
  texels written by the CPU and unrelated draws skipped. Compare
  texels with (partial + full) × 131072. The driver may still transfer
  additional bytes. Lock, fill and unlock are cumulative sampled times
  in microseconds on successful shared writes only. Divide the change
  in each time by the change in n when positive. SHADOW-VISUAL-PERF
  continues to include individual uploads too.

For the 60 FPS comparison, keep the same power source, level, camera and
logging options. Check the first rooftop fight and the crowded passage
with around 9300 to 11300 draws. Watch for old silhouettes after pickups
disappear and after moving between a wall and a roof.

## S4 — reuse validated topology and reduce repeated projection work

Keep EnhancedShadows=1, SPIDERMAN2K1FIX_SHADOW_SILHOUETTES=1 and
SPIDERMAN2K1FIX_SHADOW_UPLOAD=atlas for S4. This remains the default
upload mode when silhouettes are enabled. Select s3 to compare both CPU
paths in this build with the same S3 atlas writer. The s2, dirty and
full overrides keep their previous behavior.

* Each part still reads fresh vertices and faces and validates the live
  matrix, vertex flags and cross-part exports. A four-way cache holds
  128 entries for parts of up to 256 faces. Reuse requires the same
  stream, vertex base and counts, plus an exact match of every index,
  seam source and disable bit. A hit copies only triangle indices and
  restores the disabled and degenerate counts. Oversized parts and
  tight triangle capacity use the original face decoder.
* Measure each referenced vertex once when possible. Keep the original
  comparison order for signed zeros. Skip a fitted triangle's scan
  conversion only if its entire box is already opaque, after applying
  the usual degeneracy and work checks. The 128x128 masks, filtering,
  wall guard, R5 animation and submission order remain unchanged.
* With Log=1, SHADOW-S4 reports cumulative counts. Compare deltas over
  the same route. A miss runs the decoder and stores successful results.
  Changed counts a mismatch in face fields and evictions count replacement
  of a different stream. Reused-faces measures the volume of cache hits.
  Check capture and projection times in SHADOW-S2 with the sample counts
  in SHADOW-VISUAL-PERF. Actual frame intervals include other work too.
* Both budget groups sum separately to SHADOW-VISUAL budget. The first
  identifies eight occupied slots, exhausted frame work before projection,
  no eligible pool slot, or frame work exceeded after projection, in
  that order. The second identifies the player, other actors and items.
  Each count refers to one fallback request. The separate three-item
  limit stays in pickup-budget. Mask-budget is a subset of fit refusals.

Repeat the plugged-in rooftop route with the same resolution, density,
logging and camera. Check the first fight, wall-to-roof transition and
the final crowded passage. Include a level change to exercise stream reuse.

## S5 — restrict dynamic shadows to floors and walls

The S4 bank test sampled the same main player quad 95 units above the
player at flip 8999 and about 95.5 units below at flip 9119. An overhead
plane is a plausible source of the reported black line. The log does
not identify individual pixels.

Use the S4 settings. The surface filter is enabled with silhouettes.
Set SPIDERMAN2K1FIX_SHADOW_SURFACES=0 before launch for an S4 comparison.
Keep wall clipping, density, atlas mode, R5 and logging unchanged.

* Recheck the live Shadow2 owner and the four native corners before every
  fit, cache lookup or slot reservation. The sign of the perpendicular
  displacement along world Y distinguishes a floor from an overhead
  surface regardless of winding. Keep steep receivers within 30 degrees
  of vertical as walls. Player wall contact measured around 92–96 world
  units in the test logs. Allow 128 units and reject more distant player
  walls. Keep floor projections during high jumps.
* Skip overhead, detached and malformed planes in the existing quad
  loop. With no submission arguments on the stack, advance the original
  link once and resume at the verified list test at 0x40a372. This
  avoids both the silhouette and the native oval for the same receiver.
  When no player mesh is present, only a verified live main player
  receiver can use this filter. Unknown owners, ambiguous matches and
  other materials retain the native path. No level IDs or animation
  state changes are involved.
* SHADOW-S5 counts requests before projection. Allowed counts can
  include later native fallbacks. SHADOW-S5-PLAYER reports up to 256
  changes in player receiver identity or classification per session.
  These checks use the game's plane approximation. The extent of the
  actual wall or floor polygon remains unknown.

Watch the descent into the bank, the ceiling crawl, landing, a wall
climb and the transition to the roof. Check for the black line, the
return of the floor shadow, and unchanged pickup and character shadows.

## S6 — reduce capture and transfer costs

With silhouettes enabled and the default upload mode or `atlas`, leave
`SPIDERMAN2K1FIX_SHADOW_S6` unset or set it to `1` for both changes.
Use `0` for the previous capture and transfer paths, `headers` for
capture alone or `pairs` for transfers alone. Restart between runs.
The S5 surface rules, density and animation timing stay the same.

* Each prepared draw can copy its five material fields locally when
  the verified renderer has just read that header. The saved register,
  argument and call site must agree and the header must fit on the
  same page. Other headers and the streams they reference still use
  checked reads. No material data is cached across draws.
* Two safe masks needing updates can now share one atlas lock. A single
  update, unsafe edges and failed locks retain the existing fallback.
  The original threshold of three remains available with `0` or `headers`.

Compare the same rooftop and crowded bank route at the same power
settings. Use differences between cumulative SHADOW-S6 counters.
The header counts distinguish split draws, whole draws and checked reads.
The pair counts report opportunities and successful grouped writes.
Divide the change in sampled-pair-us by the change in frames when nonzero.
This measures all timed transfers on sampled pair frames, including
individual fallbacks. Compare with SHADOW-S2 capture time and frame
timings before attributing an FPS change to either path.

## S7 — pause and small triangles

Keep the S6 settings with silhouettes and the default upload mode or
`atlas`. With S6 at its default or `1`, both S7 paths are on by default.
Set `SPIDERMAN2K1FIX_SHADOW_S7` before launch to isolate either one.

| Value | Reuse a paused pose | Faster projection of small faces |
| --- | --- | --- |
| `1` | Yes | Yes |
| `pause` | Yes | No |
| `project` | No | Yes |
| `0` | No | No |

Selecting a partial or disabled S6 mode also leaves S7 off unless
explicitly requested. Neither change requires logging.

The pause path needs the native pause ribbon and gameplay gate, a live
level and a stopped gameplay clock on consecutive presentations. The
first paused frame captures the pose. Subsequent frames still check
the owner, receivers, part order, mesh and material headers and matrices.
Only the unchanged prefix can reuse decoded vertices, exports and faces.
A change to a part forces that part and all following parts to be decoded
again. The game still submits its own draws. Current receiver planes,
surface filtering, texture recovery and the draw queue remain live.

A full read every 31 paused frames bounds reuse if stream contents change
in place without any change to their headers or the simulation. Leaving
pause, missing a presentation or changing the gameplay clock forces a
fresh capture immediately. A menu without a recognized ribbon uses the
ordinary capture path.

The projection path uses integer edge tests for fitted triangles with a
bounding box of at most 32 texels. Ambiguous edge samples use the existing
floating-point coverage test. The mask size, work limits, feathering,
opacity and wall clipping remain unchanged.

For comparison, keep the same power settings and route. Pause for about
ten seconds with characters visible, resume and move straight away. Check
the first moving shadows and the transition between wall, ceiling and floor.
Continue through the fight in the bank. Compare equal gameplay intervals
and exclude the menu and loading transitions.

With logging on, SHADOW-S7 reports cumulative paused frames, reused and
freshly decoded parts, periodic refreshes and S7 projection attempts.
The sampled pause time and calls are a subset of SHADOW-S2 capture time
and SHADOW-VISUAL-PERF capture calls. Subtract the corresponding deltas
when comparing active gameplay. A call measures one mesh dispatch.

## S8 — reduce the cost of live silhouettes

Keep EnhancedShadows enabled and set `SPIDERMAN2K1FIX_SHADOW_SILHOUETTES=1`
again after the S7-C comparison. With the default atlas and both S6 and
S7 fully enabled, S8 is on by default. Set `SPIDERMAN2K1FIX_SHADOW_S8`
before launching the unified installer to isolate a change.

| Value | Enabled S8 paths |
| --- | --- |
| `1` | All eligible paths |
| `0` | None, for comparison with S7 |
| `mesh` | Live split mesh header reads |
| `reuse` | Tile selection and identical horizontal projections |
| `raster` | Integer coverage for medium boxes, requires S7 projection |
| `log` | Grouped shadow reports when logging is enabled |

The split renderer reads the first mesh byte before building the matrix.
After verifying both mesh selection paths and the renderer entry, S8
can copy the first eight bytes on that same page. This requires the
live ECX, stack slot, argument, matrix address and prepared call site to
agree. Other mesh headers and all vertex and face streams retain their
checked read paths. No mesh address can authorize reuse across draws.

The atlas prefers to keep tiles for owners and receivers still present
in the current capture. Every reused silhouette still needs matching
ownership, style, receiver corners, topology and valid texture data.
On an exactly horizontal plane, the vertical coordinate of each finite
actor vertex can change without altering either orthogonal projection
axis. The horizontal coordinates must match bit for bit. Pickups, slopes
and walls retain the full vertex comparison.

Fitted boxes of 33 to 96 texels use integer edge bounds in units of
1/2048 texel. Ambiguous coverage returns to the existing scanline solver.
The work charge, opacity, mask size, feathering and wall clipping remain
unchanged. This option leaves the simulation and interpolation untouched.

Only shadow reports issued together at frame end share a 16 KiB block.
The block flushes before overflow and at the end of the report. Other
threads and the per-line focus timeline retain the original logging path.

Check the initial SHADOW-S8 line for active paths. Subsequent lines count
local and checked mesh headers, eviction choices that spared a pending
tile, and hits with changed vertex heights. These are cumulative counts.
Compare the same route with S7-B, including the descent and crowded bank
fight, using the same display and power settings. Keep the pose and joint
audits off. S7-C retained HD shadows and skipped silhouette diagnostics,
so its timing difference includes the cost of logging. Compare similar
draw and actor counts and exclude loading and pause transitions.
