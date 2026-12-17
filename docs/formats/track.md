# Tracks

The nine tracks (city districts) and how a route is assembled from their
files. Every route of every track parses with both the Python reader
(`tools/track.py check`) and the C++ readers (`assetcheck`), and the
viewer draws them (`viewer track "Campbell Hills"`).

**Status:** the definition (`.tdf`), the route's texture directory and
shadow-map tables (`.d8w`), the texture pool (`.d8t`), the route material
table, the geometry layers (`.d8g`) and the baked shadow maps (`.shd`,
`_shadowMaps.txb`) are decoded from the game's loader and confirmed on all
files. So are the weather/time state and the condition masks, the node
hierarchies (`.dlh`, 130 of 132 files) and the atmospheres (`.atm`).
**Open:** the end of `.d8w`,
`.cld`, `.ocl`, `.spl`, `.pqh`/`.sqh`, glow, and the
drawing of unindexed (kind 3) objects. See [Open](#open).

## Files

Per track, e.g. *Campbell Hills*:

| File | Where | What |
|---|---|---|
| `tracks/Campbell Hills.dat` | archive | Everything below that is not loose |
| `campbell hills.tdf` | in the archive | Track definition: routes and the files each loads |
| `campbell hills_<world>.d8w` | in the archive | Per route: texture directory into the `.d8t` pool, shadow-map tables, then more data |
| `campbell hills_<world>.d8m` | in the archive | Per route: material table. **Not a mesh** despite the extension |
| `campbell hills_shad_<time>.shd` | in the archive | Per time of day (`morn`, `noon`, `eve`, `night`): shadow-map directory into the `.txb` pool |
| `campbell hills_<time>_<dry\|wet>.atm` | in the archive | Atmosphere per time of day and weather: sky colours, fog, ambient, three lights |
| `campbell hills_<world>.spl` | in the archive | Per route: starting grid and the AI's racing lines (text) |
| `campbell hills_<world>.cld` | in the archive | Per route: collision triangles (ground, kerbs, walls) |
| `.pqh`, `.sqh` | in the archive | Byte maps: the puddles and the light (below) |
| `.ocl` | in the archive | Not decoded yet (looks like an occlusion grid) |
| `tracks/Campbell Hills/campbell hills.d8t` | loose | Texture pool shared by all routes |
| `tracks/Campbell Hills/campbell hills_<layer>.d8g` | loose | Geometry layers |
| `tracks/Campbell Hills/campbell hills_*.dlh` | loose | Node hierarchies named by the `.tdf`: the sky, light flares, dynamic objects |
| `tracks/Campbell Hills/campbell hills_shadowMaps.txb` | loose | Shadow-map pool shared by all routes and times of day |

`<world>` is the route's world name without `.wld`, e.g. `campbell_r1`.
Names mix upper and lower case freely (`angel westside/` next to
`Angel Westside.dat`); the port matches them ignoring case.

Loading a route, the game opens the `.d8w` and the `.d8t` texture pool,
reads the material table, then each layer (`.d8g`) and the shadow maps.

## `.tdf`: track definition

Fixed-size records, little-endian:

| Field | Type |
|---|---|
| track name | char[32] |
| route count | uint32 |
| per route: world name | char[32], e.g. `campbell_R1.wld` |
| per route: file count | uint32 |
| per file: `conditions` | uint32 bit mask |
| per file: `mask2` | uint32 bit mask |
| per file: name | char[32]: `<layer>.lyr` or `<name>.dlh` |

A `<layer>.lyr` entry loads the loose file `<track>_<layer>.d8g`. Every
track has 12 routes (circuits R1–R4 and reversed, point-to-point, sprint,
cruise), each with 17–30 files.

### Weather and time

Loading a route, the game builds a state from two settings, wet and
night: **1** dry day, **2** wet day, **4** dry night, **8** wet
night. For each entry:

- `.dlh`: loaded only if `conditions & state` is 0, so `conditions` lists the
  states in which the file is *left out*: `sky.dlh` 10 (dry only),
  `sky_wet.dlh` 5 (wet only), `*_dynamic_day.dlh` 14 (dry day only),
  `*_dynamic_night.dlh` 1 (all but dry day: street lights also come on in
  the rain).
- `.lyr`: always loaded, with two flags for the [`.d8g`
  objects'](#d8g-geometry-layers) distance pairs: the first pair is kept when
  `conditions & state` is 0, the third when `mask2 & state` is non-zero. So
  `conditions` also hides layers from the main view: `*_puddles.lyr` 5 (wet
  only), crowds 10 (dry only). `mask2` is 0, 9, 10 or 14; 10 (the wet states)
  on buildings, barriers and trees.

## `.d8w`: route textures and shadow tables

A texture directory, then the shadow-map tables, then data not decoded yet
(about 0.5–1.3 MB; it starts with floats that look like bounding boxes,
possibly a culling tree).

| Field | Type | Meaning |
|---|---|---|
| texture count | uint32 | Total over all runs |
| run count | uint32 | |
| total | uint32 | Bytes in all runs |
| per run: gap | uint32 | Bytes between the end of the previous run and this one's start (the first run: from the start of the pool) |
| per run: size | uint32 | Bytes; equals the sum of its textures' sizes |
| per run: count | uint32 | Textures in the run |
| per texture: size | uint32 | Bytes of level data in the pool |
| per texture: header | 44 bytes | A [`.ddt` header](ddt-texture.md): format, size, mip count, sampler states, LOD bias |

A route uses ranges ("runs") of the track's pool; inside a run the textures
are stored back to back. **A run's position is the previous run's end plus
its gap**, not an offset: the first run's gap is its offset, so routes with
one run (Speedway R1) read the same either way, but later runs taken as
offsets land on other textures (Speedway R1 reverse drew crowd sprites on
its road). Checked on all 108 routes: with the gap rule, wherever two routes
put a texture at the same pool offset (34,879 textures), its header is the
same, and no run passes the pool's end; as offsets, 430 conflict.
A texture is therefore a `.ddt` file split in two:
its header here, its level data (padded to 256 bytes) in the pool. Material
texture indices count through all runs in order.

The shadow-map tables follow:

| Field | Type | Meaning |
|---|---|---|
| set count | uint32 | 4 |
| per set: name | char[32] | `shad_morn`, `shad_noon`, `shad_eve`, `shad_night` |
| per set: shadow maps | int32 × instances | Per instance: index into `<track>_<name>.shd`, −1 = none |

The tables have no length field: they hold one entry per instance of every
layer the route's `.tdf` entry lists (all `.lyr` entries in order, whatever
their `conditions`; within a layer, objects in order, then their instances).
Checked on all 108 routes × 4 sets.

## Shadow maps (`.shd`, `_shadowMaps.txb`)

A `.shd` is a texture directory exactly like the start of `.d8w` (runs
placed by the same gap rule), pointing into `<track>_shadowMaps.txb`, which
the four times of day share: their first runs tile the start of the pool
(morn, noon, eve, night), then all four sets' second runs, then their third
runs. Checked on all 9 tracks: the runs never overlap and end exactly at the
end of the pool. Later runs read at their gap as an offset land in other
maps' data: rainbow garbage on Downtown's roads.

The maps are small DXT5 textures (8×8 to 128×128, clamped), one per object
instance, addressed by the instance's second UV set. They are white where lit
and near-black grey in shadow (Downtown's morning set: shadowed texels
average RGB 13, 13, 12), with a few colour bleeds (tan, green) in places. The
blue tint of the game's shade comes from the atmosphere's ambient light, not
the maps. The evening and morning sets cast long shadows, noon short ones.

Standard Opaque multiplies its diffuse light by the map's colour
(`2 × texture × (diffuse × shadow + ambient)`,
[material-programs.md](material-programs.md)).

## `.d8t`: texture pool

Level data only, no header. Every route's textures fall inside it; each pool
has 0xB000–0x3D400 bytes after the last texture any route uses (open).

## Route material table (`.d8m`)

| Field | Type | Meaning |
|---|---|---|
| material count | uint32 | |
| per material: program | uint32 | [Material program](material-programs.md) id |
| per material: property count | uint32 | Equals the program's property count |
| per property: size | uint32 | 4 for bool, number, fraction, colour; 256 for a playlist |
| per property: value | `size` bytes | Bool 0/1, number and fraction as float, colour as `D3DCOLOR` (B, G, R, A), playlist as text |
| per material: texture count | uint32 | Equals the program's texture slot count |
| per texture slot: index | int32 | Into the route's texture directory |
| remap count | uint32 | |
| remap | int32 × count | Object material index → material; −1 for unused entries |

Properties and textures are in slot order. All 37,492 materials of the 108
routes agree with the programs' descriptors in property count, texture count
and value size, and every texture index is in range.

Programs used, most common first: Standard Opaque, Building Opaque, Standard
Alpha Test, Anim Alpha-Add, Crowd Sprite, Unlit ABlend, Tarmac, Unlit Sign
Anim, Unlit Opaque, AmbientLit, Tree-Standard, Constant Colour, Tree-Sprite,
Unlit ATest, Standard Alpha Blend, Unlit Sign Scroll, Crowd Sprite Anim,
Standard Fade-Out, Specular Opaque, Shiny Opaque, Water, Sea, Chrome, Shiny
Unlit Opaque.

## `.d8g`: geometry layers

As the game reads it:

| Field | Type | Meaning |
|---|---|---|
| section count | uint32 | |
| per section: kind | uint32 | 1 triangle list, 2 triangle strip, 3 unindexed |
| per section: object count | uint32 | |
| per object: material | uint32 | Index into the route's remap table |
| per object: sphere | float ×5 | Centre x, y, z, 1.0, radius (cm, object space) |
| per object: ranges | float ×6 | Three (near², far²) distance pairs |
| per object: element count | uint32 | Including the end marker |
| per object: declaration | 8 bytes × count | Direct3D 9 `D3DVERTEXELEMENT9`, as in [`.d8m`](d8m-mesh.md) |
| per object: stride | uint32 | Bytes per vertex |
| per object: vertex count | uint32 | |
| per object: vertices | stride × count | |
| per object: index count | uint32 | **Only in kinds 1 and 2** |
| per object: indices | uint16 × count | **Only in kinds 1 and 2** |
| per object: instance count | uint32 | |
| per object: instances | 64 bytes × count | 4×4 matrices placing the object; translation in elements 3, 7, 11 (as in [`.boh`](boh-model.md)) |

Kind 1 index counts are always multiples of 3; kind 2 strips join with
degenerate triangles like `.d8m` strips. Kind 3 objects have no index buffer
and 16-byte vertices (position + colour). All 1,031 of them use the Constant
Colour program: they are the overhead wires (power and telephone lines),
drawn as line strips (vertex counts are often odd). The viewer draws them as
one-pixel lines, as Direct3D 9 does.

The loader keeps the middle distance pair, raises the layer's maximum view
distance to its far value, and clears the first pair unless the layer was
loaded with one flag and the third unless loaded with another (the flags
are explained under [Weather and time](#weather-and-time)). Typical
values (as distances): first pair 0–1 km for buildings and 0–2 km for
terrain, so it is the main view; second about 200 m (presumably the
environment map); third about 500 m on buildings and 100 m on trees, kept in
wet states: the puddles' mirror ([effects.md](effects.md)). The game measures
the main view's and the mirror's pairs to the bounding sphere's centre.
The port draws an object in the main view
only within its first pair, measured to the centre (its environment pass
measures the second pair to the sphere's surface, not checked), and
only while driving: the viewer's whole-route view looks from kilometres
away.

**TRACK DETAIL** scales all three pairs: an object shows where
`s·near² < k·dist² ≤ s·far²`, with `s = 0.66 + 1.5 × the slider` (0.66
at 0, 1.41 at 0.5, 2.16 at 1; s = 1 at about 0.23), so the distances
move by √s, near ends too. `k` is the camera's LOD factor (taken as 1; the
environment cube's is 0.9). The slider also gives mesh LOD switches
further away (a mesh group shows where `lodMinSq ≤ f·k·dist² < lodMaxSq`,
`dist` from the camera to the group's node, `f = 1 − 0.9·clamp((s − 0.5)·2/3,
0, 1)`; the port picks the cars' levels so in races, `CarModel::setDetailView`,
and the menus' close views keep the most detailed), turns the leaves off below
0.1, and below 0.1 makes effects use their shader-1.1 technique (not
ported). The game starts a session at s = 1.56 whatever the saved slider
says, until the GRAPHICS page is closed (open); the port uses the saved
slider. Port: `TrackModel::setDetailScale`.

Objects with no first pair (far 0) are reflection geometry, drawn only into
the environment map. Across all tracks only the `*_reflect` layers have them,
and all of their objects are like that: `sky_reflect` on every track and
`DAC_Tun_reflect` in Downtown's tunnel. Drawn in the main view,
`DAC_Tun_reflect` lies on the tunnel walls and z-fights with them.

Vertex layouts seen (stride: elements): 44: position, normal, colour, UV0,
UV1; 20: position, UV0; 32: position, colour, UV0, UV1; 40: position, normal,
UV0, UV1; 32: position, normal, UV0; 16: position, colour; 36: position,
normal, colour, UV0; 64: as 44 plus 20 undeclared bytes. The second UV set
addresses the shadow maps.

**Colour is not lighting.** In lit programs the vertex colour is
`0x00000000` or `0x00FFFFFF` and Standard Opaque's shaders never read it: the
game lights these surfaces from their normals (three directional lights) times
the shadow map, plus ambient ([material-programs.md](material-programs.md)).

337 layers are named by the `.tdf` files; all parse. Nine further `.d8g`
files in the folders (`CH_Barrier`, `SSB_west`, ...) are not referenced by any
route and use an older layout without the distance pairs. 16 files are empty
(count 0).

## `.dlh`: node hierarchies

A list of nodes, then their placement in a tree:

| Field | Type | Meaning |
|---|---|---|
| node count | uint32 | |
| per node: type | uint32 | See below |
| per node: name | char[32] | e.g. `donna_cloudEVE2`, `stars03` |
| per node: fields | by type | See below |
| per node: flags | uint32 | Bits 0 and 1 each add a collision mesh (see below) |
| per node: text size | uint32 | |
| per node: text | bytes | `KEY = value` lines, e.g. `TIME_OF_DAY = NOON`, `ROTY_MIN`/`ROTY_MAX` (rotation speed) |
| root count | uint32 | |
| per placement: matrix | float ×16 | The node's world placement, not relative to its parent (the loader keeps inverse(parent) × matrix as the local one); translation in elements 3, 7, 11 |
| per placement: node | uint32 | Node index; a node may be placed several times |
| per placement: child count | uint32 | Followed by the children's placements |

Node types (readers; names of 3, 4 and 6 are guesses):

| Type | Fields |
|---|---|
| 1 mesh | A complete [`.d8m` layout A](d8m-mesh.md) mesh; each group's name field holds a material index (into the route's remap table) in its first 4 bytes, the rest is leftover tool memory |
| 2 group | none |
| 3 light | uint32 kind; kind 1 or 3: 16 bytes, kind 2: 24 bytes |
| 4 effect reference (`effect_steam`, `effect_helisound`, …) | 32 bytes |
| 5 spline | uint32 closed (77 of 83 are), uint32 knot count, per knot 3 points (x, y, z, 1): the knot, its in handle and its out handle. Paths of moving objects (below): `spline_blimp` at 126 m, trains, ... |
| 6 marker (crowds, cruise-mode moves, `tunnel` and `reverb` zones) | uint32 kind; kind 1 a box: two corners (x, y, z, 1), min then max; kind 2 a sphere: its centre (x, y, z, 1) and radius |

All 132 `.dlh` files parse to the last byte. Each trailer bit adds a
complete collision mesh in the `.ocd` layout ([car-dynamics.md](car-dynamics.md),
"Collision meshes"; the game reads them as it reads `.ocd` files), bit 0 first, always with its index list
and sphere tree: bit 0 the object's MeshCollider, bit 1 its MeshCollidee. Only
the 8 nodes with a `PHYSICS` key use them, all in Southside Beach's
`SSB_DYNAMIC_r1`/`r2` (mailbox, phone booths, newsstands, bins, a barrel):
the knock-over props. When the node is placed, the game loads
`<PHYSICS>.txt` as a dynamic-object template for them and
attaches both meshes; the template is cached by name and gets its meshes
only on its first load, so props sharing a template (six `dynamic_BIN01`)
take the first one's mesh. They would be loose rigid bodies stepped
with the cars (car-to-car impulses, sleeping after 3 s at rest, a
`trashcan` sound for the bins and barrel), but **no route loads these
two files** (no `.tdf` lists them; the game reads `.dlh` files only
through the route lists), so no race in the shipped game has them. The
port loads the same lists and so has none either. The sky files
(`sky.dlh`, `sky_wet.dlh`) hold cloud layers, star fields and the moon as
mesh nodes, each tagged with the `TIME_OF_DAY` it shows at.

### Moving objects

Every root spline node not named `centre_spline…` moves its direct children
along it, in file order, set up when the track's nodes are placed: the blimp, biplanes, airliners, helicopters, balloons, trains, cable cars
and Downtown's vans; grandchildren (propellers, lights, `effect_…` sounds)
follow their rider. 83 splines in all, 66 with riders.

- **Curve:** knots are (point, in handle, out handle); segment i
  is the cubic Bézier knot[i].point, knot[i].out, knot[i+1].in,
  knot[i+1].point, plus one back to knot 0 on a closed spline; the parameter
  is uniform within a segment (no arc length).
- **Keys:** `SPEED_MIN`, `SPEED_MAX` (cm/s; a missing key reads 0): each rider
  takes min + (max − min) · rand() / 32767, so `SPEED_MIN = 250` alone gives
  0–250 (one draw a rider, in file order; with only one key non-negative it
  takes that one, with both negative 1500). `EVEN_SPACING` (present = on, its
  value unread) spreads the riders by the knot-to-knot chords, the first at
  knot 0; otherwise one rider starts at knot 0 and several each at knot
  rand() % (number of knots), drawn after all the speeds.
- **Chords:** distances along the spline are measured on the straight chords
  between the knots (the curve at whole parameters); there is a chord from
  the last knot back to knot 0 on an open spline too, and it counts in the
  total `EVEN_SPACING` divides.
- **Even spacing, as coded:** with N riders, rider j's mark is j × total /
  (N + 1) along the chords. It starts at the first knot at or past its mark
  (at least one knot after the rider before), moved on by the stretch
  between the mark and that knot as a share of the chord just passed, so
  forwards rather than back to the mark.
- **At load** each rider faces along the curve (towards its point 0.1 further
  on), its pitch applied the other way round from a turn's and to cable cars
  too; its first turn puts that right.
- **Each frame:** the rider tracks how much of its chord is behind it, from
  its distances to the chord's two ends (the share never goes back), and
  passes a knot when it crosses the plane through it normal to the chord
  arriving there. It steers for the point on the curve 0.6 s of its speed
  further along the chords (at least ⅛ of the chord, at most 500 m; the
  lower bound is tested first, so on a chord over 4 km the eighth wins),
  turning its yaw and pitch towards it by 18 × dt × the error, at most
  6 rad/s (not within 1 m of it), and moves speed × dt along its own
  heading, so it cuts corners. In the frame it passes a knot, the rest of
  its new chord is measured with the length of the chord just finished. On
  an open spline (only the Campbell Hills train) the look-ahead ends at the
  curve's end; it slows over the last 20 m (the distance left measured from
  the chord it began the frame on) and stops at the last knot for good.
- **Orientation:** the model's nose is −z, no roll; `cablecar…` riders never
  pitch.

The port: `scene::SplineMover` (rand() is the MSVC runtime's with its default
seed 1, the game's seed is not decoded). Not ported: the trackside cameras
that ride the Southside Beach camera splines. The flares and `effect_…`
sounds on a rider follow it (`TrackModel::PlacedFlare::moving`).

### Spinning and nodding nodes

A shown mesh node with `ROTX/Y/Z_MIN` / `_MAX` or `NOD_ANG` keys turns each
frame: propellers, helicopter rotors,
searchlights, the lighthouse, pulleys, oil pumps, cranes and the sky's
cloud layers.

- **Rates** (rad/s): 10 × MIN; with MAX, MIN + (MAX − MIN) × rand()/32767
  (×10), one rand() per MAX key at load (MAX alone: 0 to it).
- **Every other frame** (the race's track objects run only then, by one
  frame's `dt`, so everything turns at half the rates above; seen in the
  running game's setting, 2026-12-17): per axis X, Y, Z in turn, `phase =
  wrapPi(phase + dt × rate)`; the node's placement becomes `base × RotX × RotY × RotZ` (the
  standard right-handed rotations, about its own origin), its subtree with
  it. With `NOD_ANG` the angle is `sin(phase) × NOD_ANG × 4` instead: a
  swing (the oil pumps' beams, the cranes, the searchlights).
- Spinning nodes inside one another compose (the pumps' arms on their
  beams); on a moving object they turn in its frame. The cloud layers turn
  about the vertical through the track origin, up to 0.02–0.07 rad/s
  (0.01–0.035 as seen, at half rate). The port turns them every frame at
  half the rate, smoothly.

The port: `TrackModel::Spinner`.

### Tunnels and reverb zones

Marker nodes named `tunnel…` or `reverb…` (first 6 letters, any case) become
zones when the track loads: a box is inside when the point,
taken into the node's frame, lies between the corners, corners included;
a sphere when the point is within the radius of its placed
centre, the radius not scaled. Downtown Angel City has two
tunnel boxes (`*_DAC_Dyn_obj_day/night.dlh`; 11 of its 16 routes' racing
lines run through them), East Angel Island two reverb boxes
(`*_EAI_dynamic_r3/r4.dlh`). The race camera asks every frame:

- the followed car in a reverb zone: its sounds get a reverb
  send of 0.5;
- the camera in a tunnel: sheltered, and the send is 0.75.
  In a wet race a sheltered camera turns its rain, splashes and screen drops
  to 0, the rain loop eases to 0, and the followed car's road noise takes the
  dry `tarmacdry` sample instead of the wet `tarmac`: the
  road under cover is dry.

The send goes to each of the car's voices (engine, effect
sounds, horn; clamped 0.15–1) with the flag, and on to the sound driver as
an EAX 4 reverb send (half the send, as a room level in millibels, into
one reverb effect slot): [audio-banks.md](audio-banks.md#reverb).
The port has the shelter (`game::TrackZones`) but no reverb, as the
game sounds on today's PCs.

## `.atm`: atmosphere

Text, `Key value...` per line, `;` comments, between `[BeginAtmosphere]` and
`[EndAtmosphere]`. One file per time of day and weather:
`<track>_<morn|noon|eve|night>_<dry|wet>.atm`. The game dispatches each key
to its own handler by name. What is decoded (the game applies an atmosphere,
blending two during transitions):

| Key | Meaning |
|---|---|
| `AmbientColour` | r g b (0–255) |
| `LightColour1`–`3` | r g b, may be negative (light 3 would darken surfaces facing down). Uploaded as value / 511; the shaders double it. The renderer sorts the three colours by r + g + b, brightest first, into c26, c27, c28; c27 is then overwritten by direction 1, c29 and c31 take directions 2 and 3, and **nothing writes c30**. So for the track **direction 1 carries the brightest colour, direction 2 the dimmest, the middle one is lost and light 3 is off** (seen at run time: West Anderson morning, c26 = LightColour1, c28 = LightColour3 −124 −120 −130; Downtown/West Anderson night, c26 = LightColour3 +70, c28 = LightColour1 −100; c30 = 0 throughout). Some draws later get lights 1 and 2 again unsorted (which draws is open; the port gives the cars these: with the sorted set, a car's parts facing light 2 took the negative colour and went black on some headings, which the game's car does not) |
| `LightDirection1`–`3` | elevation, azimuth in degrees; the direction the light travels is (cos e · sin a, −sin e, cos e · cos a). Light 1 is the sun |
| `FogColourFront`, `FogColourBack` | r g b, packed as a `D3DCOLOR`; the fog's colour is blended between them by the camera's heading: back × (1 − t) + front × t, t = \|wrap(a + SkyAngle)\| / π, a from the camera's matrix (−heading for a level camera). Open: the sign the port uses (+heading, front at 0) against the game's |
| `FogColour` | r g b: sets both `FogColourFront` and `FogColourBack` (a later line wins). The front-end scenes (garage, showroom, dealer, rolling, arcade cars, default) use it instead of the pair |
| `FogNear`, `FogFar` | cm; FogNear is 0 in every file. The fog is **exponential**: the share 1 − exp(−0.5 × z / FogFar), z the view's depth (cm along the camera's forward axis): none at the camera, 39 % at FogFar, more beyond. FLT_MAX: no fog |
| `FogMin`, `FogMax` | 0–255; stored by the game and never used in drawing (27 and 207 in every file but `engstrom district_night_wet.atm`, 0 and 255) |
| `ShadowSet` | 0–3: overrides the shadow set (`shad_morn` … `shad_night`); most wet files use 3 |
| `SkyColourFront`/`Back`, `HorizonColourFront`/`Back`, `ZenithColour`, `SkyAngle` (degrees), `SkyHeightFactor` | The sky dome (below) |
| `SkyLuminosity`, `SkyHeightManual` | The dome's vertex alpha (× 255; default 0.25) and how far below the eye it sits (default 500; 150 in Angel North Central's and Angel SuperSpeedway's 16 files); below |
| `SkyColour` | Not used by the dome; open |
| `SunShape`, `SunFlare`, `SunSize`, `SunFlareSize`, `SunAngle`, `SunReflection`, `SunReflectionSize` | The sun and its flare and reflection textures ([effects.md](effects.md#the-sun)) |
| `ExposureBias`, `LightBlur` | Post-processing, open |
| `Wet`, `Night`, `NightRoadShininess` | The weather and night flags; the night road's shine (open) |
| `MinRainOnTime`, `MaxRainOnTime`, `MinRainOffTime`, `MaxRainOffTime` | Seconds: the rain comes in bursts on and off, each drawn between its bounds (below) |
| `MinRoadWetness`, `MaxRoadWetness`, `RoadWetnessTime` | The road's wetness starts at the minimum and rises while it rains, by intensity / `RoadWetnessTime` a second, up to the maximum (below) |

**How the fog is drawn**: the device's table fog (`D3DFOG_EXP`, density
0.5 / FogFar, the fog colour) for every draw below shader model 3, the same
formula in the shader model 3 programs (Standard Opaque, the day road);
off for the sky, the light flares, the night road (`road3` ignores the fog
its vertex shader works out) and materials with "Disable Fog". The menus'
3D views get their atmosphere's fog the same way. Open: a capture of a
draw on real hardware (the shader model 1/2 materials' fog rests on
Direct3D 9's documented rules). Port: `gfx::Atmosphere::fogDensity`.

**The sky dome** (built when the level loads, drawn by
the Sky program): a triangle strip of 8 bands
between 9 rings, 33 points round each, radius 5000 about the camera (the
shader scales it by a constant not decoded), the lowest ring 100 below the
eye. Point j of ring i: a = j/32, turned a·2π + SkyAngle + π about the
vertical; up angle (π/2)(i/8). Colours: t = 1 − |2a − 1| (front, back,
front again round the dome); horizon H = lerp(HorizonColourFront,
HorizonColourBack, t); sky S likewise from the SkyColour pair (half
horizon, half zenith when a key is missing); e = 1 − (1 −
i/8)^SkyHeightFactor; colour = lerp(H, S, 2e) for e < ½, lerp(S, Zenith,
2e − 1) above. Defaults: SkyColourFront/Back 0 (so
halfway: 12 files leave out SkyColourFront, 8 SkyColourBack),
SkyHeightFactor 4. Every sky, light and fog value can also be blended
with a second atmosphere (the apply and dome code lerp by a factor when
one is set); what sets it is open. The vertices' alpha is SkyLuminosity ×
255. The game draws it round the eye lowered by
SkyHeightManual, vertex colours only, no fog, after the opaque track and
before the transparent (so it fills only what the track leaves open; the
shader's scale, c52.x, is not decoded); in each face of the cars'
environment cube likewise. Into the puddles' mirror it is drawn
flipped about a point 50 above the eye.
Port: `TrackModel::buildSkyDome`, drawn first with no depth writes (the
same picture, as the port's dome lies behind everything), lowered by
SkyHeightManual, its alpha SkyLuminosity (opaque, `gfx::BlendMode::Sky`).

**The rain** (every frame; the level keeps the
wetness and its bounds, 1 / RoadWetnessTime, the intensity, whether it is
raining, its timer and the on/off bounds): when the timer
runs out the rain flips on or off and the next time is drawn between the
on or off bounds; the intensity moves 0.5 a second towards 1 while it
rains and 0 when not; the wetness grows by intensity / RoadWetnessTime a
second within its bounds (it never dries). Defaults: rain
throughout at full intensity on a fully wet road; the first burst lasts
`MaxRainOnTime`. 19 of the 36 wet atmospheres set the keys: most rain in
bursts of up to 60 s with up to 30 s dry between, the road wetting from
0 over 200 s (to 0.5 in the mornings); some nights in 5–10 s bursts.
The wetness goes to the renderer (the road's wet look) and the wet-road
spray, not to grip (the wet surfaces' own). Port: `game::Weather`.

## `.spl`: route splines

Text ("Jet Spline File", `;;` comments). Every route has one:

| Line | Meaning |
|---|---|
| `GRIDPOINT x y z heading` | A starting position, pole first (6 per route; 4 in six routes). Heading in radians about y: 0 faces +z, π/2 faces +x |
| `BEGINSPLINE name` … `ENDSPLINE` | A racing line: `FAST`, `ATTACK` and `CENTRE` in every route |
| `POINT x y z a b` | A point of the current line; `a` and `b` are written as `1.0f` (meaning open) |
| `ROUTETYPE POINT2POINT n` | In the 27 point-to-point and sprint routes: point `n` of the lines is the finish. Every line is a loop (its last point is 10–100 m from its first); see [game-modes.md](game-modes.md) |

The viewer places a car on the pole position (`viewer track
"Downtown Angel City" --car 350z`). Grid heights are about 17 cm above the racing
line's points, presumably the car's rest height.

## Collision (`.cld`)

All 108 parse
(`src/assets/track_collision.*`, `assetcheck`; 507,568 triangles):

| Field | Type | Meaning |
|---|---|---|
| surface count | uint32 | 1–3 |
| per surface | uint32 type, float ×5 | Type (0, 1, 2; not read by collision), `μ` (1.0 road, 0.8–0.9 others), restitution (1.0), a float (0), `low`, `high` (cm). Ground: `low ≥ −100` lowers the surface by `−low`. Walls: they span `low`…`high` about their points (see [car-dynamics.md](car-dynamics.md#collisions)) |
| vertex count | uint32 | |
| per vertex | float ×4 | x, y, z, 1 (cm, track space) |
| triangle count | uint32 | |
| per triangle | uint32 ×3, float ×4 | Vertex indices; the unit normal (x, y, z, 0) of the winding |
| per triangle | uint8 | Surface index (`& 0x7f`); padded to 4 bytes |
| edge count | uint32 | |
| per edge | float ×4, float ×4 | Walls as polylines: edge *i* runs from its point to edge *i + 1*'s, along a horizontal normal facing the road (w 1). A normal w other than 1 ends a chain (no wall to the next point). Checked on all 125 routes: every other edge's normal is perpendicular to its segment |
| per edge | uint8 | Surface index (`& 0x7f`; always 0, the ±100 m wall); padded to 4 bytes |
| index box | float ×4 | The quadtree's extent: min x, min z, max x, max z (cm) |
| index size | uint32 | Bytes of nodes that follow; the file ends with them |
| nodes | | The quadtree in pre-order (a node, then its four children's subtrees) |

**Quadtree nodes.** Each starts with a flags word (bit 0: a leaf; the game
sets bit 1 on nodes that live in the file). An inner node is 32 bytes:
flags, four child slots (filled when the game links the tree, 0 in the
file), split x, split z (floats), an unused word; its children cover
(x < split, z < split), (x >, z <), (x <, z >), (x >, z >) in that order. A
leaf is 20 bytes: flags, triangle count, a slot, edge count, a slot, then
the triangle indices and the edge indices (uint32). A triangle sits in
every leaf it reaches (Angel North r1: 2306 triangles, 66271 references,
13789 leaves, depth 11). Checked on all 108 shipped `.cld`: the nodes fill
the size exactly and every index is in range.

**The game's gather** over an xz box (a body's bounding sphere's square):
depth first from the root, into a node whose extent overlaps the box (edges
inclusive), children in the order above; in a leaf, each triangle not yet
taken whose corners reach strictly inside the box on both axes, in stored
order. Each body remembers the deepest node strictly holding its box and
starts its next gather there while the box stays strictly inside it, else
from the root. The order matters: the cars' tyre contacts are numbered in
it ([car-dynamics.md](car-dynamics.md), "Tyre model").

The port keeps the triangles and walls in its own grid
(`physics::CollisionMesh`) for the cars' ray casts and hull queries, and
walks the game's quadtree where the order matters
(`CollisionMesh::gatherInOrder`).

## Byte maps (`.pqh`, `.sqh`)

`<track>_<n>.pqh` and `<track>_<n>.sqh`, n = the time of day 0–3, are one
format: a raster
over the ground plane, 2 bits a texel, in 64 × 64 tiles each a quadtree
down to 8 × 8 leaf blocks. The `.pqh` is the **puddle map** (0, ⅓, ⅔, 1
over the puddle layer; the four of a track are the same but for padding),
read by the wheel spray and the wet-road sound as (0.05 + puddle) × 0.04
× wetness × speed; the `.sqh` the **light map** of the time of day (n: morn
0, noon 1, eve 2, night 3; they differ), how much light reaches the ground,
0..1 (LEAVES and the Xbox ground rush shade by it). All little-endian:

| offset | type | field |
|---|---|---|
| 0x00 | int32 ×2 | width W, height H (texels; Campbell Hills 2048 × 2048) |
| 0x08 | int32 | base, added to the value |
| 0x0c | int32 | 255, unused |
| 0x10 | float | divisor: value = round(code / divisor) + base (3/255: codes to 0, 85, 170, 255) |
| 0x14 | float ×4 | min x, y, z, pad |
| 0x24 | float ×4 | max x, y, z, pad |
| 0x34 | int32 ×2 | node count N, leaf block count B |
| 0x3c | uint32 × (W/64)(H/64) | each tile's root, row-major by z tile |
| … | uint16 ×4 × N | nodes: a child per quadrant (x < ½ z < ½, x ≥ ½, z ≥ ½, both) |
| … | uint16 ×8 × B | leaf blocks: 8 rows, texel x in bits 2x..2x+1 |

A child below 255 is the code of a uniform quadrant; from 255 on it is a
node (child − 255), or at the 8 × 8 level a leaf block (child − 255). The
texel under world (x, z): i = trunc((x − minX) / ((maxX − minX)/W) + ½), j
= trunc(H − (z − minZ) / ((maxZ − minZ)/H) + ½) (row 0 at max z), both
clamped; the sample is the value / 255. Cells are 40 × 62 cm on Campbell
Hills. Port: `assets::ByteMap`; `TrackModel::puddles`.

## Environment maps

The game renders each car's reflection cube from the track around it,
drawing objects within their second distance range (about 200 m, see
[`.d8g`](#d8g-geometry-layers)) and the sky. An object whose second pair is
0, 0 is not drawn into it: most overhead wires (856 of the telepole layers'
wire objects) are such, so the cars' glass does not show them; a few wires
and the lights' layers carry a pair and do. The viewer does the same at
128×128 per face (the menu cube maps' size). How often follows the
game's REFLECTION option: at
3 all six faces every frame, at 1 or 2 the even faces one frame and the odd
ones the next, at 0 none (the viewer's `--reflection`, default 2); a small
target may draw fewer a frame, in turn (`config/limits/<target>.toml`,
[vita.md](../port/vita.md) "Speed"). Each
face draws only the objects whose bounding sphere may show in its 90°
view, and the main view and the puddles' mirror skip those outside the
camera's view likewise (`scene::Frustum`; the game tests spheres against
the camera's frustum too);
`TrackModel::drawEnvironment`, `scene::renderEnvironment`. The game skips
it while the renderer's detail is below 0.8. **Open:** the game's
cube size, the exact selection, and what tells levels 1 and 2 apart.

## Merged draws

The port's own (not the game's): a route's static objects that share all
their drawing state (a layer object's material, its instance's lighting and
shadow map's page) are merged when the route loads (`scene::TrackBatches`):
their vertices placed in the world (the position by the instance's matrix,
the normal by its 3 × 3 part, as the vertex shaders do), into meshes of at
most 65,536 vertices, ordered by 32 m squares along a Z-order curve. Every
object keeps its own tests (the distance pairs, the view, the cube faces,
the mirror); each pass draws a group's shown objects as runs of neighbours,
one draw a run, where it would have drawn the group's first. Left on their
own: objects whose order counts (blended ones, and the Sky blend's: opaque
but writing no depth), animated materials, trees, tree sprites and crowds
(their vertex shaders use the object's origin), decals (depth bias),
objects of more than 2,048 vertices, the moving and spinning nodes.

The shadow maps of objects that would share a group but for them go into
2048-texel-wide pages (`scene::ShadowAtlas`), one per format (DXT1, DXT5),
and the objects' second UVs are placed on the page. Measured on West
Anderson, Campbell Hills and Engstrom District (all routes' maps, every
time of day): the maps are single-level, clamped, 8 to 256 texels a side,
and every object's second UVs lie within 0..1, so clamping only matters to
bilinear filtering at a map's edge. Each map keeps its blocks as they are,
inside a gutter of one block whose texels repeat its edge texels (the edge
block's colours and alphas, the edge texel's index): exact, nothing
re-encoded. Not the sea's maps (its lookup is moved by its ripples, past a
gutter), nor A8R8G8B8 ones. The maps only merged objects use are freed.

West Anderson (R1): 3,458 of 3,961 draws in 227 batches (244,631 vertices),
its 554 maps in one 2048 × 2048 DXT5 page. The viewer's screenshots run on
a 1/60 s clock of their own, so two runs compare; with and without
(`viewer --no-merge`, `--reflection 3`), a picture differs by a few levels
at most in all but about a hundred scattered pixels (the rounding of the
placed vertices and UVs).

## Open

- The end of `.d8w`; `.ocl`; what `.spl` `POINT`'s last two values
  mean.
- How the ambient colour is scaled for the shaders. The lighting is not
  right yet by eye. (The sky gradient, the sky dome above; the sun and
  flares, [effects.md](effects.md) "The sun" and "Light flares"; and the
  fog formula, above, are decoded and ported.)
- Glow: night shaders write window brightness to alpha (presumably for a
  bloom pass, `LightBlur`), which is not implemented.
- Whether the game draws the wires as line strips (assumed) or lists.
- Texture animation units: the viewer reads scroll speeds as texture widths
  per second and frame rates as cells per second.
