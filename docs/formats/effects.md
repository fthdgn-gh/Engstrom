# Effects (`effects.dat`, `.fxo`)

The shaders behind the material programs. `effects.dat` holds 74 compiled
Direct3D 9 effects (`Material_<Name>.fxo`), a few noise and lookup textures
(`.dds`), and `filelist.txt`, which lists every file with its original
capitalisation.

Tool: `tools/fxo_dump.py` prints an effect's names and disassembles its
embedded shaders (Windows only; uses `d3dcompiler_47.dll`):

```sh
python -I tools/fxo_dump.py --archive GAME/effects.dat --names FileNames.list --match carglass
```

**Status:** container decoded: `tools/fx2_effect.py` parses all 74 effects
to the last byte (parameters, techniques, passes, render states, embedded
shaders), following the layout Wine's D3DX implementation reads. How
material keys reach the shader constants is in game code, one class per
program: see [material-programs.md](material-programs.md).

```sh
python -I tools/fx2_effect.py --archive GAME/effects.dat --names FileNames.list --match carglass
```

## What is inside an effect

An `.fxo` is a compiled Direct3D 9 effect (fx_2_0; starts `01 09 FF FE`).
Readable names in it include:

- **shared parameters**: `cModel2World`, `cNormal2World`, `cWorld2View`,
  `cView2Clip`, `cWorld2Clip`, `cModel2Clip`, `cAmbientColour`, three
  directional lights `cLight1`–`cLight3` (`m_colour`, `m_direction`),
  `cCameraPosition`, `cFogColor`, `cFogDensity`, `cTime`, `cCloudProject`,
  `C_VSC_SPECULAR_COLOUR`, `C_VSC_SPECULAR_POWER`, texture offset/scale pairs
  and a per-effect user block (`C_VSC_USER`, e.g. `C52_P8`);
- **techniques**, usually a shader version, a Matrox variant and a
  fixed-function fallback, chosen by annotations such as
  `vendorid==matrox` and `USEFFV`. For `Material_CarGlass`: `CarGlass`,
  `CarGlassMatrox`, `FFCarGlass`.

Every shader found so far is **shader model 1.1** (`vs_1_1`, `ps_1_1`), with
about 10 pixel instructions. They translate directly to modern shaders and
fit an OpenGL ES 2-class GPU such as the Vita's.

## Effects

`2DBlur`, `2TexModulare`, `2TexModulareSpec`, `AmbientLit`, `AnimAlphaAdd`,
`Antialias`, `BlurredShadow`, `Building`, `BuildingNight`,
`BuildingOpaque`, `BuildingOpaqueNight`, `CarBodyBase`,
`CarBody_Paint_NoReflect`, `CarGlass`, `Chrome`, `CloudSprite`,
`ColouredSpecABlend`, `ColouredSpecABlendAdditive`, `ColouredSpecOpaque`,
`ConstColour`, `CrowdSprite`, `CrowdSpriteAnim`, `Exposure`,
`fadeToConstColour`, `Font`, `Glass`, `Grass`, `HeatHaze`, `LightFlare`,
`Line`, `LitSprite`, `MotionBlur`, `SceneColorMatrix`, `SceneRadialBlur`,
`SeaNoShadow`, `SeaShadow`, `SeaShadowNight`, `ShinyOpaque`,
`ShinyUnlitATest`, `ShinyUnlitOpaque`, `Sky`, `SpecATest`, `SpecMapOpaque`,
`SpecOpaque`, `StdABlend`, `StdATestNoShadow`, `StdATestShadow`,
`StdATestShadowNight`, `StdFadeOut`, `StdOpaqueNoShad`, `StdOpaqueShad`,
`StdOpaqueShadNight`, `Tarmac`, `TarmacNight`, `TarmacNoShadow`,
`TexShape2D`, `TreeSprite`, `TreeStandard`, `UnlitABlend`, `UnlitATest`,
`UnlitOpaque`, `UnlitOpaque2nd`, `UnlitSignAnim`, `UnlitSignScroll`,
`UnlitSprite`, `VertCol2Tex`, `VertColABlend`, `VertColABlendRefract`,
`VertColATest`, `VertColOpaque`, `VertColoured`, `VertColouredUnlit`,
`Water`, `WaterTool` (each `Material_<Name>.fxo`).

### `Water` (the wet races' puddles)

Used only by the `*_puddles` layers, drawn in the wet states. The pixel
shader (`ps_2_x`, technique `Water`):

- `S0` the material's Texture: only its **alpha** is used, as the puddle
  mask (drawn as a colour it shows as white blotches);
- `S1` a **mirrored render of the scene**, sampled projectively at the
  pixel's screen position (`t1`, y flipped) offset by the perturbation
  noise `noise2_64_DXT3.dds` (`S4`, at `t4`, scaled by `scaler`): the
  ripples;
- `S2` the material's Noise at uv × (U-Tile, V-Tile): its blue channel
  scales the opacity;
- `S3` a normalising cube for the view vector; with the vertex normal it
  gives f = saturate((1 − 2·saturate(n·v))²);
- colour = reflection × (1 + 4 × reflection.a); alpha = mask × noise ×
  opacity.

The opacity is W × (f × Front-Opacity + (1 − f) × Side-Opacity), W the
road's wetness: the game stores the two
opacities crossed, and uploads `shine` = (99, 99,
W·Side, W·Front), so the SM2 shader's lerp(shine.z, shine.w, f) favours
Front at grazing and face-on views and Side around 60°. (The SM1.1
technique blends them the other way round; PC players with SM2 cards saw
this one.) The ripple: `scaler` = (30 sin a + 70, 40 cos a + 60), the
noise at (0.002 x + 0.002, 0.002 z + t) moving the projected place and its
w; `t` grows by 0.0005 and `a` by 0.0348889 each time the material is applied (the port:
60 a second). No fog.

**The mirror:** every frame, before the main
view, the scene is drawn into a 256×256 target (colour with alpha, its own
depth) cleared to (0, 0, 0, 0), with the main view's camera, view and
projection (squeezed into the square) and the far plane at the route's
reflection distance, culling flipped. What goes in: the track objects with
a third distance pair, which the loader keeps only in the states of the
layer's `mask2` (the wet ones: buildings, barriers, trees, the route
props), shown when the camera is within that pair of the mirrored centre,
each instance mirrored about y = h, h the highest ground on the camera's
vertical (the game flips the instance's local y axis, a reflection only
for upright instances; the port reflects); opaque ones first, then the
sky dome (flipped about a point
50 above the eye), then the transparent in reverse; then the wet-road light
streaks. No cars: the game draws none into the mirror. With REFLECTION 0
only the sky and the streaks go in. The far plane: per layer min(farthest third far²,
5000 × largest radius²), the largest over the route, square-rooted (about
690–880 m wet; 0 dry, and no pass).

Port: `gfx::Shading::Water`, `TrackModel::drawMirrored`, the viewer's
`PuddleMirror`, with the (1 + 4a) brightening.

### What the materials write to alpha

The target's alpha matters twice: the Water shader brightens the mirror
by 1 + 4 × its alpha, and car paint and glass read their environment map's
alpha. Every material writes it the game's way (the effects' states,
`tools/fx2_effect.py`; analysis notes `puddle-reflections-decoding.md` §8):

- **0** from most opaque programs: Standard Opaque and Alpha Test, Shiny,
  Specular, Ambient-Lit, the unlit, sign, sea, crowd and tree programs.
  They draw with ALPHABLENDENABLE, SRCBLEND = BLENDFACTOR 0x00FFFFFF,
  DESTBLEND = ZERO: the colour as it is, alpha × 0; the unlit and specular
  opaque ones take alpha from the empty TEMP register.
- **Nothing** from alpha-blended programs (COLORWRITEENABLE 7): they leave
  the alpha as it was.
- **+ a²** from additive ones (SRCALPHA, ONE, alpha blended like colour):
  the lamps' flares and the wet-road streaks.
- **The sky** its vertex alpha, `SkyLuminosity` (0.25 by default; 0.05–0.3
  wet), unblended and without depth writes: the mirrored sky ×1.2–2.2.
- **Tarmac** 2 × texture alpha × the lit colour's blue (road3 / road2).
- **BuildingOpaque** by day reflects a static environment cube where its
  texture's alpha is below 1: colour = lerp(lit, environment, (1 − a)/2),
  alpha = environment alpha × (1 − a)/2. See "Building glass" below.
  Its fresnel constants (Side/Front Fresnel go to `c0.w`/`c1.w`, the shader
  reads `.x`, never set: 0 on nearly every object at run time) leave the
  fresnel out. At night, (1 − a) × the night-light's blue × 3.
- Constant Colour its colour's alpha.
- Chrome on tracks the texture's alpha (as the cars'); Shiny Opaque and
  Shiny Unlit Opaque 0.

Port: `gfx::WrittenAlpha` per draw (`TrackModel` by program),
`BlendMode::Sky`, and the device's blend states (alpha blending writes RGB
only; additive adds a²). Since the cars' environment map now carries the
game's alpha (mostly the sky's), car glass is clearer and paint's
environment boost smaller than before.

### Building glass

What BuildingOpaque's windows reflect by day, on every route, wet or dry:
a static environment cube that the game renders once as a race loads (and
again after a lost device), from the route's `env_camera` node (the
route's `<track>_<code>_camera_env_R<n>.dlh`, a single node, its world
position; without one, 100 m over the origin). It is rendered as the cars'
live environment is: all six faces, near 1 cm and far 100 km, the sky dome,
the track's objects within their environment range of that point, the
flares' reflections; no cars. In every environment render (this one and
the cars' each frame) the glass itself reflects `testenv` (a near-black
256² DXT1 cube in `textures.dat`) instead. The cube is the same size as the
cars' in the port (128²); the game's own size is not traced. It is not
`arcade_env`, and not the cars' live cube.

### `Tarmac` (roads)

Program `0x0b`; techniques by shader tier (rendering-audit.md). Samplers in
`road2`/`road3`: `s0` the material's Base Texture, `s1` `cloudcast.dds`
(the cloud shadows), `s2` the shadow map (second UV set), `s3`
`roadnoise_DXT1.dds`. Constants the game sets:
pixel `c0` = AmbientColour / 511 (`g_psAmbientColor`); at night pixel `c0`
= the level's road shininess (presumably
NightRoadShininess) and `c2` the ambient; `c1` = LightColour1 / 511 (used by
the shader model 1.1 technique). The `road3` pixel shader (ps_3_0):

```
fine    = noise(world.xz × 0.0225).g × 0.16 + 0.02
cloud   = (cloudcast(cloudUV + (fine × 0.025, 0)).g × 0.7 + 0.5) × 1.25
shade   = cloud × shadowMap
light   = (ambient + Σ max(n·−Lᵢ, 0) × colourᵢ)          (vertex shader)
H       = normalize(normalize(world − camera) + L₁)        (L: direction travelled)
e       = base.a ≤ 0.75 ? 12 : 4.5
spec    = shade × (0.8, 0.8, 0.7) × saturate(max(−n·H, 0)^e) × base.a × 3
coarse  = noise(world.xz × 0.000321).g × 0.2
colour  = (light × shade + c0) × (base.rgb + fine + coarse) + spec
```

then exponential fog (`cFogColor`, `cFogDensity`).

**Cloud shadows** (`cCloudProject`, c46–c49, set with cTime c45 each
frame): with L the sun's direction (LightDirection1), X =
normalize((L × (1, 0, 0)) × L) and Y = normalize(L × X) (also uploaded as
c43/c44, `C_VSC_DIRLIGHT1_XAXIS/YAXIS`), c46 = (X·s, t′·0.015), c47 =
(Y·s, 0), c48 = (L·s, t′·0.015); the vertex shader takes cloudUV =
(world·c46, world·c47) (`dp4`, world w = 1). The scale and clock depend on
what is being drawn: mode
0 s = 1/300 000, t′ = 2.25 t; mode 1 s = 1/20 000, t′ = t (cTime = (t, 1,
0)); mode 2 (menu screens) s = 1/20 000, t′ = 0; t the scene clock. The
race is taken to be the mode-1 renderer (which holds the race's
HUD messages: GUESS), so the shadows are a 200 m texture drifting 3 m/s
across the sun. Port: `TrackModel::setCloudShadows`, `FrameParams::cloudU/V`. The material's own
properties (Shininess, Specular Colour, Specular Highlight, Mask Alpha PS2)
are not read by the PC shaders. The shader model 1.1 technique differs: a
fixed exponent of 8, the highlight coloured by LightColour1, and the light
doubled (`mul_x2`).


**At night** the game picks `Material_TarmacNight`: `s0` the base texture, `s1` the camber function (a
64×64 procedural texture, `proc_material_tarmacnight_camber_function.dds` in
effects.dat), `s2` the shadow map, `s3` the puddles' mirror (no texture on dry routes); pixel `c0.w` = `NightRoadShininess`
(0.04–0.15, night atmospheres only), `c2` the ambient.
Its `road3` (ps_3_0):

```
camber = camberTex(world.xz × 0.0065) − 0.5;   r = 1 − base.a
mirror = mirrorRT(screen + camber.xy × 29.5 r)          (projective)
colour = 2 × base × shadow × (vertex light + ambient)
       + sat(8 × NightRoadShininess × camber.z × (0.1 + r/2) × mirror)
alpha  = base.a × colour.b × 4
```

No road noise and no cloud shadows: the doubled light and the missing
noise roughly cancel, so night roads are about as bright as the day
formula would draw them; wet ones also mirror the scene where the texture
is shiny. Port: `gfx::Shading::TarmacNight`.

### Effect definitions (`effectsdefs_*.txt`)

Particle effects are defined in `scripts.dat`: the game reads
`effectsdefs_com.txt`, then `effectsdefs_dry.txt` or `effectsdefs_wet.txt`
by the race's weather when the race starts; a definition replaces an earlier one
of the same name. Blocks `[BeginEffect] name` … `[EndEffect]` of `KEY
values` lines; `;` starts a comment; values may be separated by commas and
end in `f` (`20.0f`). `SAME_AS name` copies another definition's values
(all but the name). Unset keys keep the `[BeginEffect]`
defaults, which match the file's own header comment except
`LOD_OFF_MUL` (code: 1 000 000, comment: 1). `BASE_TYPE` picks the kind of
effect: SMOKE 0, FRAMEBUFFER 1, WHEELSPIN 2, LEAVES 3, TRACKS 4,
SPARKS 5, FLAKES 6, GROUNDRUSH 7, FLAT 8, RAIN 9, SPLASH 10, SMEAR 11,
GRASS 12 (6, 8 and 12 create nothing; 7 creates an object whose per-frame
step is a stub returning 1, so the camera's `ground_rush_street` and
`ground_rush_scrub` never draw on PC, though the Xbox game draws them: see
[Ground rush](#ground-rush-base_type-groundrush-xbox-only)). Key offsets in the definition:
[audio-banks.md](audio-banks.md) and the port's `assets::EffectDef`.

**Detail scaling** (at `[EndEffect]`): each definition is scaled by the game's detail factor d (8 on
capable hardware, 0.5 on weak) as it is read. Below 1 every
class's NUM_POINTS × d. From 1: SMOKE NUM_POINTS × k and GROWTH_RATE ÷ k,
k = 1 + d/8; LEAVES NUM_POINTS × 2d; SPARKS NUM_POINTS × d/2, START_SIZE ÷
(1 + 0.1 (d − 1)), GROWTH_RATE ÷ (1 + 0.05 (d − 1)); other classes as
written. Then NUM_POINTS is capped at 3000. `SAME_AS` copies the scaled
values and the copy's own `[EndEffect]` scales them again, so what a
definition inherits is scaled twice: `skid_Tarmac` (`SAME_AS skid_Base`
alone) has 120 points and growth 37.5 at d = 8, `skid_base` 60 and 75.

Port: `assets::EffectDefs` reads them (with the detail factor:
`scene::kEffectDetail` = 8, or a small target's lower one from
`config/limits/<target>.toml`, the Vita's 1: [vita.md](../port/vita.md) "Speed"); `scene::loadEffectDefs` layers the
game's files and every mod's `effects/*.txt` (later wins);
`scene::createEffect` makes the class for a definition. Mods may add keys
of their own (kept in `EffectDef::values`).

### Smoke (BASE_TYPE SMOKE, WHEELSPIN)

A particle effect: skid smoke (`skid_*`), drain steam (`steam`), chimney smoke
(`Chim_Smoke`), the wet-road spray (`wet_Tarmac`) and, as FRAMEBUFFER, the
heat haze. It reads only MATERIAL_NAME, NUM_POINTS, COLOUR_START,
EMIT_INTERVAL, START_SIZE, GROWTH_RATE, GRAVITY, FOLLOW_FRAC, FOLLOW_FADE,
FADEIN_TIME, INITIAL_TEMP, COOLING_RATE, WIND_RESISTANCE, RANDOM_DRIFT,
TRIGGER_LEVEL, MIN_AMOUNT and LIFETIME; COLOUR_END, COLOUR_VARY,
BRIGHTNESS_RANGE, AGE_RANGE, ROTATION_RATE, EMIT_SPEED, EMIT_DIRECTION,
SPEED_RANGE, NUM_TEXTURES, BOUNCINESS, MAX_VIS_SIZE and LOD_OFF_MUL belong
to other classes. GRAVITY and INITIAL_TEMP are speeds in cm/s, not the
"0 to 1" of the file's comment.

- NUM_POINTS and GROWTH_RATE as scaled for detail (above). Lifetime L =
  LIFETIME, or NUM_POINTS × EMIT_INTERVAL when 0.
- **Emission:** an accumulator counts down 0.02 s a frame
  while the amount ≥ TRIGGER_LEVEL; each EMIT_INTERVAL of it spawns one
  particle into a ring of NUM_POINTS slots (the oldest is overwritten), at
  most 12 a frame, at the emitter − its velocity × (0.01 + 0.007k) s. No
  starting velocity. The amount does not change the rate.
- **Motion**, velocities only: `U = (wind × WIND_RESISTANCE −
  GRAVITY·ŷ)(1 − f) + v_emitter·f + D`, `U.y += INITIAL_TEMP / (1 +
  COOLING_RATE × age)`, `pos += U·dt`, with `f = (1 − min(age/L ×
  FOLLOW_FADE, 1)) × FOLLOW_FRAC` and D a new random kick each frame,
  RANDOM_DRIFT × (MIN_AMOUNT + (1 − MIN_AMOUNT) × amount) × (r − ½, r,
  r − ½) (upward on average). The wind: a base wind (0;
  nothing sets it), gusts 50 × (cos(0.002 x + t), 0, sin(0.003 z + 1.5 t))
  cm/s, and for each car a push away from it of d × min(50 × |v_car −
  v_emitter| / max(3|d|² − 200², 1), 15) within about 11.5 m (cars over
  100 m/s count as still).
- **Look**: size = START_SIZE + GROWTH_RATE × age × min(amount + 0.25, 1);
  a camera-facing quad 2 × size across pulled size towards the camera; all
  sprites roll together at 0.3 rad/s; the texture is turned
  0/90/180/270° by slot. Colour: 0.4 × (manager colour +
  COLOUR_START), the manager's lit or shade colour by a ground map not yet
  decoded (the port uses lit); alpha 0.64 × COLOUR_START's × (1 − age/L),
  faded in over FADEIN_TIME, × 1.5 into the vertex.

Port: `scene::SmokeEffect` (the countdown uses the frame's time: the
game's rate at 50 frames a second).

### Surface effects (`surfaceeffects.txt`)

Which effect each ground makes: `[BeginSurfaceEffect] NAME` …
`[EndSurfaceEffect]` blocks of `KIND effect` lines, kinds `WHEELSPIN`
(the skid sound), `SKID`, `TRACKS`, `SPARKS`, `FLAKES`, `RUSH`. The game
indexes the blocks in file order by the ground's surface id: 0 `TARMAC_DRY`,
1 `SAND_DRY`, 2 `GRASS_DRY`, then the three wet ones. TRACKS: tarmac
`tracks_tarmac`, sand `tracks_sand`, grass (and wet sand) `tracks_grass`.
Reader: `assets::parseSurfaceEffects`.

### Tyre smoke and spray (the wheels' SKID effects)

Each wheel has two SMOKE effects, made with the car and attached to it:
the SKID effects of
surfaceeffects.txt's TARMAC and SAND records. Dry: `skid_Tarmac` (grey
smoke) and `skid_sand` (brown dust); wet: `wet_Tarmac` (spray) and
`skid_base`. Grass uses the sand one. Every frame
the wheel's ground picks one;
the other is set to 0 (its puffs fade out). The emitter sits 25 cm under
the contact point and moves with the car (its velocity, cm/s, feeds
FOLLOW_FRAC). The amount, for a wheel in contact:

- dry: (crash smoke + slide + spin) × k, k = 0.4 (1.0 in Cruise, the game's
  name for Show Off), clamped to 0..1. The car's crash smoke is its crash
  value: 50 after a crash that deformed the car, 0 again once the body is
  free, so a dented car's wheels smoke fully until then.
- wet: (0.05 + the puddle map under the wheel) × 0.04 × road wetness ×
  the car's speed (m/s), clamped; the puddle map is the track's `.pqh`
  ([track.md](track.md#byte-maps-pqh-sqh)), 0, ⅓, ⅔ or 1 under the wheel.

A wheel off the ground, or a muted car, gets 0. Port: the viewer's
`TrackEffects` (`createWheelSmoke`, `driveWheelSmoke`).

### Sparks (BASE_TYPE SPARKS)

A fountain of streaks that keeps no particles, updated and drawn in one
step. Every frame the effects' random generator (a 17-word lagged
generator) is reseeded with 0, so particle
k draws the same six numbers r1..r6 each frame. With t the burst's clock,
A the amount, D EMIT_DIRECTION, P the emitter's current position:

    s   = (r1 + 1) · EMIT_SPEED
    f   = frac(t / (s · AGE_RANGE))                  phase, loops
    V   = A · (2(r4 − ½) D.x, r3 D.y, 2(r2 − ½) D.z) + Vb
    X(φ) = P + V s φ + (0, (r6 + ¼) GRAVITY φ², 0)
    streak from X(f) to X(f + GROWTH_RATE), half-width (r5 + 1) · A · START_SIZE
    across the view (camera forward × the streak), colour COLOUR_START → COLOUR_END by f

The quad's corners are X1 − d + w, X1 + d + w, X2 − d − w, X2 + d − w
(d = X2 − X1), uv (0,0), (1,0), (0,1), (1,1). Vb = −½ A × the direction of
the emitter's velocity (set with the amount): the sparks fly back
against the car's motion. Since P is the current position, the fountain
moves with the car. Colours are raw: no lighting.

**Bursts:** a burst starts when the amount goes above
TRIGGER_LEVEL (that frame keeps the clock) and then runs on whatever the
amount, the clock advancing by the frame time (at most 0.04 s). Each time
the amount is set above 0, the burst's end moves to t + 500 × AGE_RANGE (0.25 s for sparks,
nitro and flakes, 0.5 s for smoke and wheel sand); past it the clock and
amount go back to 0. Keys read: MATERIAL_NAME, NUM_POINTS, COLOUR_START,
COLOUR_END, AGE_RANGE, START_SIZE, GROWTH_RATE, GRAVITY, EMIT_DIRECTION,
EMIT_SPEED, TRIGGER_LEVEL, MIN_AMOUNT; not BOUNCINESS, SPEED_RANGE, the
colour variation, LOD or the smoke keys.

**Drivers** (the car's effects, all attached to the car):

| Effect | Where | Amount |
|---|---|---|
| `chassis_sparks` (TARMAC_DRY's SPARKS, any ground), `chassis_smoke` | the last body contact, moving with the car | the scrape level (0.04 × the contact speed, m/s; decays 5 a second) |
| `explode_sparks`, `explode_smoke`, `chassis_flakes` (TARMAC_DRY's FLAKES) | the same | a crash: 0.0004 × the impulse, only while `explode_sparks` is not bursting (one burst at a time; it freezes for the burst) |
| `wheel_sand` (dry) / `wheel_spray` (wet) | each wheel's node, 25 cm down | dry sand only: 0.01 × wheel spin (rad/s) + 0.0008 × its speed (cm/s), clamped; wet: 0.3 + the spray amount of the tyre smoke when that is above 0.01 (unclamped); falls 0.05 a frame |
| `nitro` | each exhaust node (EXHAUST_S, EXHAUST_O), 30 cm behind | while the nitro fires: (engine rad/s − 160) × 0.002, clamped, × a fade-in (3 a second); dies at 4 a second per exhaust. Colours: the car's paint, each channel at least 96, alpha 191 → 0 |

Materials: `spike02` (sparks) and `nitroflame` are Vert-Col Alpha Blend
additive; smoke and sand `smoke_tarmac`, spray `water01`; flakes `flake`,
alpha-tested.

**Nitro flame mesh** (updated with the nitro sparks):
`exhaust_flame.d8m` (material `exhaust_flame`: Vert-Col Alpha Blend,
additive, alpha texture `flame01`) under each exhaust node, shown while the
nitro level is above 0.005. Each frame its local matrix is translate(0, 0,
−35) · rotZ(45°) · scale(w, w, −L), w = (2u + 0.007) × fade and L = (0.01 ×
level + 3u) × fade, u a new `rand()` / 32767 (3, 2, 2 become 5, 3, 3 when
an application setting, not identified, is set).

Port: `scene::SparksEffect`; the drivers in the viewer's `CarVisuals`. Not
ported: the frustum test (drawing only), the wheel node's own speed (the
car's is used).

### Skid marks (BASE_TYPE TRACKS)

Dry races only: one
skid-mark effect per car, made with the car's other effects, with a strip
list per wheel. The definitions:

| Name | Material (alpha texture) | Colour, alpha | START_SIZE | TRIGGER_LEVEL, MIN_AMOUNT, BRIGHTNESS_RANGE |
|---|---|---|---|---|
| `tracks_tarmac` (= `tracks_base`) | `track_tarmac` (`skid_a_01`) | black, 180 | 0.08 | 0.6, 0, 0.25 |
| `tracks_sand` | `track_sand` (`skidsand_a_01`) | 130 80 30, 220 | 0.1 | 0, 1, 0 |
| `tracks_grass` | `track_sand` | 55 45 9, 110 | 0.1 | 0.5, 1, 0 |

**Laying** (each frame). A wheel
in contact marks with a = clamp(slide + spin, 0, 1). The edge towards its
axle partner uses the average of the two when the partner is in the air or
sliding, and a wheel whose partner is in the air gets +0.5. A wheel marks
while its two edges add up to TRIGGER_LEVEL or more. Each edge's strength
is (a + MIN_AMOUNT − T) / (1 − T) × (1 − BR + BR × random). On sand the
marks never stop; on tarmac they need a real slide or spin. A point is
committed when the wheel has moved 70.7 cm (horizontally) since its last
one, or when a mark starts or stops. It is stored as bytes: the offset from
the car in 2.2 cm units, the edge strengths, and the half-width direction
(117 + 10 × random long, across the travel). A mark's first point fades
in (strength MIN_AMOUNT). The ground's definition takes over one frame
after the wheel reaches it.

**Ageing**: the points sit in a ring per car, NUM_POINTS (1000) divided
by the cars in the race, shared by its four wheels (each entry holds one
step for all four); one entry is never used, so a car keeps NUM_POINTS /
cars − 1 steps. A strip holds at most 26 points; each wheel has 240 / cars
strips. The ring moves on only when a point is committed, so marks last
until the car has laid that many more points; there is no fading with age.
A strip the ring cuts below 4 points is dropped whole.

**Drawing:** each strip a triangle
strip, 10 cm above the contact points, the half-width × START_SIZE either
side (tarmac about 19.5 cm wide), u alternating 0, 1 along it, v across;
colour COLOUR_START, alpha strength × its alpha / 255. Strips beyond
LOD_OFF_MUL × 1e6 (60 m) from the camera, horizontally, are skipped. No
depth bias; the material is Vert-Col Alpha Blend (the texture gives the
alpha). The game's first-vertex alpha ramp overflows a byte and is not
copied.

Port: `scene::SkidMarks` (laying), `scene::SkidMarkRenderer` (one draw per
material for every car), fed by the viewer from `game::CarEffects` once a
drawn frame (a replay's `--from` skips them). The port keeps each wheel's
marks as ribbons of points (at most 26 a ribbon, 240 / cars ribbons a
wheel) and forgets points older than the car's last NUM_POINTS / cars − 1
steps, dropping a ribbon cut below 4 points, which ages them as the ring
does. Its own choices, which look the same or
nearly so: points at full precision (not 2.2 cm steps), a ribbon's edges
across the travel worked out from its neighbouring points when drawn, the
random shading and width drawn once a point, and a new ground's look
starting a new ribbon at the wheel (no mixed ribbon).

### Car shadow and neon

In a race the drop shadow and the neon underglow are one ground decal per
car, made with the car (the garage
uses the static `gen_shadow`/`gen_neon` meshes instead: each stretched to
the car, x to 1.25 × the car's width over the mesh's, z to its length over
the mesh's; the neon mesh drawn added in the car's neon colour when its
slot is fitted (the workshop and the dynamometer; `play::ShowroomView`)). Footprint: the
car's model bounds with x × 1.25 and z × 1.1 about the model's origin.
Each frame the footprint is laid flat, turned with the car's
heading (the up axis's level part blended in as the car rolls or pitches);
the track's **collision** triangles under it with normal.y > 0.5 and a
corner below the car's roof + 5 cm are lifted 5 cm, mapped (u left to
right, v rear to front), clipped to 0 < u, v < 1 (Sutherland–Hodgman), at
most 100 triangles and 300 vertices; within about 100 m of the camera.
Drawn twice: Unlit ABlend with `gen_shadow` (constant
opacity: no fade with height or time of day), then, with neon, Coloured
Spec ABlend additive with `gen_neon` in the neon colour.

Neon: the car record's visual slot 9; when the game randomises a car's
parts it fits neon to every car, its colour one of
`cardefs.txt`'s `[NeonColour]` list (six). Each frame: full
colour at night; by day × (0.4 − 0.1 s), s = min(the car's light level /
0.7, 1) (below); × (1 − clamp(4 (1 − up.y), 0, 1)), off
past about 41° of tilt; alpha 0x80 (the pixel shader takes alpha from the
texture only). Damage above 0.5 makes it flicker off one frame in four;
above 0.99 it is gone. Port: `scene::GroundDecal` (the player's car
has no neon until the visual parts are decoded).

**The car's light level** L (0..1): how lit the ground round the car is,
from the track's light map (`.sqh`, "Byte maps" in track.md), stepped once
a game frame. Once the car is more than 100 cm from where the map was last
read (and at the start), the target is the mean of four texels at world
x ± 140 cm and z ± 140 cm round it (the cross does not turn with the car),
0 in a tunnel zone or with no map. L starts at the target, then moves
towards it by at most 4·10⁻⁵ × max(speed, 500) a frame (speed in cm/s,
the last frame's), clamped to 0..1. Its share s = min(L / 0.7, 1) dims
the neon by day and sets the projected shadow's strength (0.25 × s): a car
in the map's shade casts almost none. By day the game also scales the
car's own two directional lights by L (the paint's highlight with them; not
the ambient, and not on the lamps' meshes: brake, reverse, headlights, nor the sponsor
decal); at night it does not. Port: `game::CarLight`,
`scene::CarModel::setLightLevel` (`gfx::DrawCall::lightScale`). Open: the
wheels take one sample at their own place (the port uses the car's).

**Headlight beam** (night only, made with the car): a second
decal of the same kind per car, with no shadow texture and `headlight_b`
added in its second texture slot, V flipped, colour `0xff62607c` (98, 96, 124). Footprint from the car's bounds:
x × 7, z from 0.8 × the front to the front
plus 3 × the car's length: on a 350Z about 12.6 m wide and
13 m long. The game also scales the bounds' x by 1.2 into a
copy it never reads. In wet daytime races the headlights are on but no beam
is laid. The bumper and bonnet views hide their car with its shadow and
neon but not its beam (the flag they set on it is not the one its draw
reads), so the beam stays on the road ahead. Port:
`GroundDecal::headlightFootprint`.

**Projected shadow** (SHADOWS = YES; the decal is drawn either way). Each
car's meshes carry dedicated shadow casters: groups with bit 1 of their
`.d8m` flags (a low-detail chassis hull, `<car>_chass`, and the spoilers),
which the normal pass never draws. By day each frame (every car, the
option only gates the drawing):

- **Silhouette**: the casters, constant white and opaque, drawn into a
  256 × 256 texture cleared to black, by an orthographic camera looking
  along `LightDirection1` (not renormalised). Its axes are R = normalize(D ×
  (1, 0, 0)) and U = R × D. It stands at C − D·(r + 5), with near 0.01 and
  far 3r + 10, and has a half-extent of r (across × 1.333 with widescreen
  on). C and r are the car's bounding sphere: the centre's offset from the
  car is taken once and kept in world axes, so it does not turn with the
  car.
- **Receivers**: the track's collision triangles with normal.y > 0.5 whose
  extent meets the x–z box round C ± rU ± rR, from −r to r + 300 along D
  (no height limit). They are lifted 9 cm, at most 333 triangles.
  Projected along D: u = 0.5 + (P − C)·U / 2r, v = 0.5 − (P − C)·R / 2r,
  clipped to the unit square, at most 998 vertices. The widescreen
  camera's 1.333 is not in u, so the shadow comes out narrower across.
- **Draw** (`Material_BlurredShadow`, before the car's decal, within
  ~100 m of the camera): black, alpha 0.25 × p × the mean blue of four
  taps half a texel apart. Blend SRCALPHA/INVSRCALPHA, no depth writes, no
  culling, no fog. p is the car's light level (taken as 1, as for the neon).
  Whether the shader's tap offset really reaches it on PC is open: if not,
  the four taps coincide.

Port: `scene::ProjectedShadow`, `CarModel::drawSilhouette`.

### Night shadows

At night (an atmosphere with `Night` or `WorldShadowAdditive`; shipped,
the night ones only) each car has two projected shadows instead of the
sun's, cast away from street lamps.

- **The lamps**: every light node of the `.dlh` files loaded for the race
  (on shipped tracks the light-flare files, 118 to 373 lamps), at their
  placements' world positions, in load order: route entry, then placement
  order.
- **The grid** (built at load from the lamps' x and z; fewer than two
  lamps: none): over the lamps' bounding box, with s the smallest
  horizontal distance between two lamps (at least 2000 cm), the columns
  are round(x span × 2 / s), the rows likewise in z (Engstrom District:
  73 × 105). Each cell keeps the two lamps nearest its centre
  (horizontally) among those within ceil(5000 × 2 / s) cells of their own
  cell (their index round(span fraction × n − 0.5)); on a tie the earlier
  lamp stays. Every cell starts as (lamp 0, lamp 1) unreached, so a cell no
  lamp reaches keeps that, and one only lamp 0 reaches ends as (0, 0).
- **Each frame**: the cell under the car (its x and z, truncated, clamped
  to the grid) gives the nearest lamp for the first shadow and the second
  for the other. Each is cast along the car's position minus the lamp's
  (in 3-D), with strength × max(2 − 0.001 × horizontal distance in cm, 0):
  twice the day's darkness under a lamp, gone 20 m from it. The first
  shadow's strength is the car's light level over 0.7 (as by day), the
  second's 1.

Open: the game converts with the rounding of the thread that loads the
race, taken as round to nearest (truncating would make some grids one
column or row smaller). Port: `game::LampGrid`, `CarVisuals::renderShadows`.

### Leaves and litter (BASE_TYPE LEAVES)

When a race has loaded, the game puts a patch at each point
of the FAST racing line with chance 0.3: `Leaves` (150 pieces, `leaf1`,
alpha-tested) in Angel North Central, Campbell Hills and Angel Westside,
`Litter` (20, `street_rubbish`, 8 texture cells) elsewhere, by the track's
district (port: `config/scattered-effects.toml`). `Bin_Litter` sits on
knock-over bins in Southside Beach's `.dlh`, attached to a node, which
leaves every piece dead: it draws nothing.

A patch: R = (1 + 0.4 d) × RANDOM_DRIFT (d
the detail factor: 8 → 84 m). Pieces start lying on the ground in a square
of side R/2 about the point (dropped by the ground ray from R above; 2 cm
up), size START_SIZE + rand × GROWTH_RATE (the half-diagonal), each with its
own drift direction × 0.05 × RANDOM_DRIFT. Per frame:
`v ×= 1 − WIND_RESISTANCE`; only in the air `v += wind × WIND_RESISTANCE`,
`v.y −= GRAVITY + (0.7 − D) × 20`; `p += (v + drift × D) dt`, D the
tumbling piece's |normal.y| (lying pieces get no wind: passing cars do not
lift them). A piece more than R from the point (across), or with chance
EMIT_INTERVAL a frame, goes back up to R/2 above a new spot and flutters
down; landing stops it. Tumbling: angles from shared per-index tables
turning at 10 × S rad/s (S 0.25–0.75) on the race clock; lying pieces lie
flat at their own yaw. Colour: lit × f + shade × (1 − f), lit = 0.75 ×
(manager lit + COLOUR_START), shade = 0.4 × (manager shade + COLOUR_START),
f = ½ ℓ lying or ℓ × D in the air (ℓ the track's light map, `.sqh`, where the
piece last found the ground; 1 without one).
Drawn within 122.5 m (6e6 × LOD_OFF_MUL cm²), when the Detail option is at
least 0.1. N is the scaled NUM_POINTS (× 2d: 2400 leaves, 320 pieces of
litter at d = 8). **The game draws only half of them**: it asks for N
triangles for N quads, so 1200 of 2400 leaves and 160 of 320 pieces of
litter show; the port draws them all.

Port: `scene::LeavesEffect`, the per-frame constants stepped at 60 a
second.

### Ground rush (BASE_TYPE GROUNDRUSH, Xbox only)

The camera makes `ground_rush_street` (slot 0) and `ground_rush_scrub`
(slot 1) in dry races. The PC game's per-frame step is a
stub, so they never show; the Xbox game draws them, and so does the port
with the viewer's `--xbox-effects` (`scene::GroundRushEffect`).

- **Cards.** `NUM_POINTS` (≤ 500) cards, each a random cell of the
  material's bitmap (`NUM_TEXTURES` cells, 4 across), stay where they lie
  until the camera is more than √2 × `RANDOM_DRIFT` from them (57 m), or
  jumps more than 10 m in a frame (all of them).
- **Placing one.** Size `START_SIZE` + u × `GROWTH_RATE`. From 0.707 ×
  `RANDOM_DRIFT` ahead along the camera's motion, a line as long runs to a
  random side; where it meets a wall (the camera's wall test) the card
  lands, pulled back toward the road by `FOLLOW_FADE` × u³ of the line and
  its size × (1 − u³). Then it drops to the ground (− 2 cm). No wall, a
  camera jump, no ground or the wrong surface leave it at size 0, waiting
  near the camera unseen: the litter shows only on tarmac (collision types
  0, 3), the scrub only on sand and grass (1, 2, 4, 5).
- **Shape.** Not a billboard: two triangles folded along a vertical edge
  at the card's foot, at a random yaw, |`BOUNCINESS`| × size tall.
  Negative `BOUNCINESS` (the litter, −0.5) draws the cell upside down;
  positive (the scrub, 1.2) sinks the card a further 10 cm.
- **Colour.** By day 0.75 × (shade + (lit − shade) × ℓ), alpha 192, ℓ
  the track's light map where the card lies (`<track>_<n>.sqh`,
  [track.md](track.md#byte-maps-pqh-sqh)); at night (the level's night
  flag, which the camera hands the effect) 0.5 × (lit + shade),
  capped at 255, alpha 150. `COLOUR_START` and `COLOUR_VARY` are not read.

### The sun

The sun is a light flare (drawn the same way as the lamps' and the cars'
flares), made at race setup
 when the atmosphere names a `SunFlare`. Every frame it is
moved to camera − 200000 × D: D takes its azimuth from
`LightDirection1` and its elevation from `SunAngle` (from the light itself
when `SunAngle` is 0). So the sun sits where the light comes from, with its
own height; `SkyAngle` and the camera's heading play no part.

Drawn as a camera-facing additive quad, white, the
`SunFlare` texture, half-size 1000 × `SunFlareSize` at 200000 away (90 is
about 24° across half). No distance or angle fade. With occlusion queries
it is all or nothing: hidden when no pixel of a 32×32 point at the sun
passes the depth test; without them the game draws it depth-tested at full
strength. The port follows the query path (below). `SunShape` and
`SunSize` are read but never drawn: the flare is the sun.
`SunReflection` is a billboard drawn only into the cars' environment map:
camera-facing, turned 45°, half-diagonal 4000 × `SunReflectionSize`, white,
additive. Some files name `sun01_env_red`, whose colour is
all black: with the additive blend it adds nothing, in the game as here. Some files leave the sun out (commented-out keys) or make it
tiny (`SunFlareSize 0.00001`).

Example, Campbell Hills evening (dry): `LightDirection1 30.0 128`,
`Sunangle 24`, `SunFlareSize 90`: the flare stands 24° up at azimuth 128°.

Port: `scene::Sun` (flare after the scene, reflection in the environment
cube).

### Light flares

Any node whose text has a `LIGHTFLARE` key gets a flare at the node, the
beam along the node's −Y, when the node is placed: the
`.dlh` light nodes of the tracks (`*_lamp_FLARE.dlh`, `*_streetlight.dlh`)
and the cars' `.boh` light nodes. Lamps show when their file loads: its
route conditions leave `Campbell Hills_ch_lamp_FLARE.dlh` out on dry days;
there is no other time-of-day test.

| Key | Default | Meaning |
|---|---|---|
| `LIGHTFLARE` | (required) | the flare texture |
| `LIGHTFLARE_SIZE` | 100 | width (cm) far away |
| `LIGHTFLARE_FALLOFF_MIN`, `_MAX` | 2, 8 | degrees off the beam: full within MIN, gone at MAX |
| `LIGHTFLARE_OFFSET` | 20 | the occlusion test point, cm along the beam |
| `LIGHTFLARE_REFLECTION`, `_REFLECTION_SIZE` | none, 300 | the light in the cars' environment map (lamps within 50 m) |
| `LIGHTFLARE_YREFLECTION`, `_YREFLECT_SIZE_X`/`_Y`, `_YREFLECT_ALPHA_TOP`/`_BOTTOM` | none, 100, 200, 128, 64 | the streak on a wet road |
| `LIGHTFLARE_BRIGHTNESS` | 1 | read, never used |

In a dry race a `LIGHTFLARE_DRY…` key (`DRYYREFLECTION`,
`DRYYREFLECT_SIZE_X`…) replaces its plain one; no shipped file has one.
Shipped lamps: SIZE 2000 (some 5000, 15000), FALLOFF 90/180 (full in the
front half, fading over the back; the Campbell Hills streetlight 30/95),
YREFLECT 450 × 1200 on 17 of 28.

Each frame, with d the distance
to the camera, t the angle term ((cos θ − cos MIN) / (cos MAX − cos MIN),
at least 0; skipped above 1), p = d · sin(horizontal FOV):

    fade  = clamp(1 − (d − 20000) / 10000, 0, 1)      full to 200 m, gone at 300 m
    s     = clamp(0.002 p, 0.2, 1)
    half  = p / (p + 2000) · SIZE · (1 − t) / 2 / s
    alpha = (1 − t) · fade · 255,  colour white

A camera-facing square of side 2·half, additive (SRCALPHA, ONE), no fog,
drawn after the scene, batched by
texture. Far flares tend to SIZE/2 wide in the world, so they shrink on
screen as 1/d; near ones are held up by 1/s. With occlusion queries a
32×32 point at the light decides visibility (vis = pixels / 1024: the
lamp flares fade by it, the sun's is all or nothing) and the quads draw
without a depth test. Without queries vis is 1 and they are depth-tested.
The port follows the query path: the flares draw over the scene, and the
vertex shader counts the pixels of the 32×32 square (at the light moved
`LIGHTFLARE_OFFSET` along the beam) that pass LESS_EQUAL against the
frame's depth, read in a pass of its own (`gfx::DrawCall::occlusion`); off-
frame pixels do not count. Unlike the game's query it is not a frame late.
With the port's ANTI-ALIASING on (a multisampled depth it cannot read) and
on the Vita they take the game's path without queries.
The reflections and streaks draw without a depth test too, as the game's.

Port: `assets::parseLightFlare`, `scene::LightFlares` (track lamps and
cars' head- and brake lights: [boh-model.md, "Lights"](boh-model.md#lights)).
Lamps with a `LIGHTFLARE_REFLECTION` within 50 m of the car show in its
environment map (a billboard facing the cube camera, turned 45°,
half-diagonal REFLECTION_SIZE / 2, white, additive; no fade).

**Wet-road streaks** (`LIGHTFLARE_YREFLECTION`): drawn into the puddles'
mirror after the mirrored track, so they show only through the puddles.
Each lit flare with a Y-reflection texture: its light mirrored below the
highest ground under it (M = (x, g − |y − g|, z); g found again when the
light moves across, 0 without ground), within 200 m of the camera, a
camera-facing rectangle YREFLECT_SIZE_X wide and _Y tall centred on M,
alpha ALPHA_BOTTOM at its bottom to ALPHA_TOP at its top, both × (1 − t),
t the falloff (as the flare's) against the beam mirrored (−Y.x, +Y.y,
−Y.z), clamped, with no cut past FALLOFF_MAX; additive. With the street
lamps' falloff (30–95° on Campbell Hills) a lamp seen from road level is
nearly side-on, so its streak is faint until the camera is near it.
Port: `LightFlares::drawStreaks` (the cars' lights are placed a frame late
for it: the viewer places them after the mirror).

### Weather presets

What the game ties to wet and dry, it keeps in code: the atmosphere file
(`_dry`/`_wet`), the effect definitions set, the camera's effects
(`rain1`, `rainsplash1`, `rainblob1` and the `rain` loop in
the wet; `ground_rush_street` and `ground_rush_scrub` in the dry) and the
wet surfaces. The port keeps these in `config/weather.toml`, one `[Name]`
table a preset (Clear and Wet as the game's), so mods can change them or
add presets (`game::WeatherPreset`; the viewer's `--weather NAME`).

### Rain (wet races)

Wet races' cameras make three effects from `effectsdefs_wet.txt` when
they are made; each frame the camera sets the falling
rain's and the splashes' amount to the rain's intensity (the weather in
[track.md](track.md)). Units are cm.

**`rain1`** (BASE_TYPE RAIN): no
particles are kept. Every frame NUM_POINTS (250) × amount streaks are
scattered at random, centred RANDOM_DRIFT (10 m) ahead of the camera along
its forward axis, ±0.75 × RANDOM_DRIFT across (x, z) and ±0.5625 ×
RANDOM_DRIFT up and down. Each is a quad from p to p + (0, START_SIZE, 0) +
the camera's move since the last frame (so the rain streaks at speed),
BOUNCINESS (2) wide along the camera's right axis; uv (0,1) bottom, (0,0)
top. Colour: the one all effects share, set from the atmosphere: 0.6 × (AmbientColour + LightColour1 × the light's
height, −direction.y), or 0.9 × AmbientColour at night (`Night`), alpha 56.
Material `rain1`: Vert-Col Alpha Blend, texture `rain1`. That effect
(`Material_VertColABlend`) is fixed-function: colour = texture × vertex
colour × 2 (`MODULATE2X`), alpha = texture × vertex alpha, src-alpha
blending, no depth writes; so the drops are about twice as bright as their
colour (0.6 × … ≈ 122 → 244 at noon in Campbell Hills).

**`rainsplash1`** (SPLASH):
NUM_POINTS splashes kept, the first NUM_POINTS × amount drawn. Each plays
the NUM_TEXTURES (16) frames of a 4 × 4 sheet (`splash01`), starting at a
random frame and advancing FOLLOW_FADE (2) frames a game frame. When it
starts over, or the camera moved more than 10 m across in a frame, it moves to camera + 0.1 × the camera's last
move + (±0.75, 0, ±0.75) × RANDOM_DRIFT (40 m), dropped to the ground by a
vertical ray down from y = 1e6, 2e6 long, whatever the camera's height
(the topmost surface, so under a bridge on the bridge; if it
misses, again at half the offset), 2 cm into the ground. Quad START_SIZE (12) tall,
BOUNCINESS (12) wide along the camera's right axis, colour as the rain's,
alpha 128.

**`rainblob1`** (SMEAR): NUM_POINTS (250) drops in
the frame's pixels, y down. Reads only NUM_POINTS, START_SIZE, GROWTH_RATE,
EMIT_SPEED, GRAVITY and RANDOM_DRIFT; the texture is fixed (`rainsmear`, not
MATERIAL_NAME). Its intensity I, set by the camera each frame, is 0.2 × the
rain plus, in the slipstream of a car, 0.8 × that car's wheel spray (the
average of its 4 wheels') × the road's wetness × (1 − distance from the
slipstream point / 447 cm); 0 under shelter (the camera in a tunnel: [track.md](track.md#tunnels-and-reverb-zones)).

Each frame, with dt capped at 0.05 s and the camera's move Δ (cm a frame,
S = |Δ| + 0.1; over 1000 a cut: nothing moves): drops below N × I come back
when dead or 10 % off the screen (the bottom is tested against the right
edge, sic) with size (START_SIZE + u × GROWTH_RATE) × (I + 1)/2 at a random
place. Each moves by v × size × dt, v = a push of (r + 10) × S² ×
EMIT_SPEED away from (centre x, 0.75 × height) while the camera goes
forward, GRAVITY down, −0.1 × the camera's acceleration along its right and
up axes, and a wobble (S × RANDOM_DRIFT + 4) × (cos((0.004 S + 0.1) x),
sin((0.003 S + 0.1) y)). Alpha is the low byte of (1 − life) × 102; life
grows by (10 + S)(0.2 I + 0.8) × 0.01 × dt. Every 10 px moved a trail point
size wide goes into a 6-entry ring.

Drawn over the scene (`TexShape2D`: pixels to clip space, source alpha /
inverse, no depth, no culling): each trail as a strip, uv 0.5..0.6, alpha
rising from 0 at its oldest point; then every drop as a 2·size square.

Port: `scene::RainEffect`, `scene::RainSplashes` (the animation at 60 game
frames a second), `scene::ScreenDrops` (the camera's motion per 1/60 s, as
the game's per frame depends on the frame rate).

Material programs ([materials.md](materials.md)) presumably map onto these,
with variants for shadows and night (e.g. `Standard Opaque` →
`StdOpaqueShad` / `StdOpaqueNoShad` / `StdOpaqueShadNight`). **Open:** where
that mapping lives.

### Motion blur

With the MOBLUR option on (the options' `MOBLUR_BUT`;
two other settings can turn all post effects off), the
frame's scene renders into one of two screen-size targets and the last
frame's final image is blended over it (effect
`Material_MotionBlur`: source alpha over inverse, RGB only, texture colour,
vertex alpha): an 8-triangle fan over the screen with alpha `c` at the
centre, `ea = clamp(1.5 e, 0.05, 0.99)` at the corners and `(ea + c) × 128`
(of 255) at the edge midpoints, sampling the previous image at
`0.5 + (screen − 0.5) × 0.985` (1.52% magnified about the centre). The
targets then swap, so the result feeds the next frame: moving things leave
trails that fade by the alpha each frame and drift outwards. `e` and `c`
come from the camera ([cameras.md](cameras.md), "Zoom, shake and blur"): the
edges blur with speed, the centre only with nitro. `SceneRadialBlur` is not
used by the PC game.

The camera cuts' transition runs on the same targets and material
([cameras.md](cameras.md), "Cut transition").

The port: `play::MotionBlur` (on by default; `--no-motion-blur`), the scene
in a render texture marked as the window's frame (`FrameParams::Target::main`,
so the flares' occlusion test keeps the window's depth), the blend inside that
frame, then the image shown full screen with the HUD over it. The game's
order of the screen drops against the blur is not known; the port blurs them
with the scene. The blend takes the fan's alpha alone (`DrawCall::vertexAlpha`),
not the kept image's, which holds what the materials wrote to alpha.
Open: the code's streaking at speed against a video judged sharp at
210 km/h without nitro (the research's camera note).

### Depth of field

With the DEPTH OF FIELD option on (`DOF_BUT`; forced off on the
fixed-function tier), the game softens the picture by depth, but only on two
cameras: the TV director's **trackside shot** (after the finish and in
replays, [cameras.md](cameras.md), "TV shots") and the replay's one-frame
**NEXT CAR hold**. The chase and in-car views, the other TV shots, the intro
and the menus' 3D views never get it. A command-line switch (`-rf`) forces it
on every view; the release game does not use it.

It runs after the motion blur and before the exposure, on the frame's scene
image, and is not a smooth blur. The previous frame's image (the one the
motion blur reads) is drawn into a 512 × 256 buffer, and that small image is
laid back over the scene four times, as screen-filling quads at four depths,
each blending by an alpha of its own (source alpha over inverse, RGB only),
depth-tested against the scene and writing no depth. Each sampling is
1/256 of the image up and to the left (`Material_2DBlur` with its four
taps at offset 0).

The focus is the followed car's point 1 m up (with no car, 30 m ahead of
the eye). With `Df` its view depth and the game's near plane `n` (15 cm), the
quad for step `k` lies at the depth where a pixel's depth value equals the
focus's moved by `k/Df`: `d = Df × n / (n − k)`. In the game's order:

| Step `k` | Plane | Alpha (of 255) | Touches |
|---|---|---|---|
| +10 | 3.0 × Df | 63 | what lies beyond it |
| +4.5 | 1.43 × Df | 30 | what lies beyond it |
| −12 | 0.556 × Df | 30 | what lies nearer (depth test GREATER) |
| −20 | 0.429 × Df | 102 | what lies nearer |

So a pixel takes 0.336 of the small image beyond 3 × Df, 0.118 from 1.43 to
3 × Df, nothing between 0.556 and 1.43 × Df, 0.118 from 0.429 to 0.556 × Df
and 0.471 nearer than that. A plane nearer than the near plane (a focus
under 35 cm away) touches nothing. The alphas are those of the game's x87
path; its SSE path rounds them to 64, 31, 31 and 102. As the result feeds the
next frame's image, the softening builds up over a few frames of a shot.

Open: whether the blur program's vertex shader runs for the game's
pre-transformed quads (the taps are then the four corner-dependent sets
of a 1/256 spread, not one); the race camera's own near plane (the steps
move with it); the depth test the first two quads inherit (taken as the
game's usual LESSEQUAL).

The port: `play::DepthOfField`, on the motion blur's targets: the small
image made before the scene's frame begins, the four quads placed in world
space at the planes' view depths (the port's own depth range differs, so the
planes are placed by distance, as above), drawn with `DrawCall::depthGreater`
for the steps in front. The viewer's `--no-depth-of-field` turns it off and
`--force-depth-of-field` is the game's `-rf`.

### Exposure and glow

After the motion blur, with the GLOW option on and a shader card, the game
shows a race frame **times a gain E** (`Material_Exposure`: 2 × texture ×
E/2) and adds a glow over it. E follows the frame: each frame the middle
60 % of the image (u and v 0.2 to 0.8) is drawn at 128 × 64 as luminance
(0.30 R + 0.59 G + 0.11 B), read back, and from its 256-step histogram come
L98 (the level with 2 % of the pixels above it) and the mean; then
err = 0.8 − (0.7·L98 + 0.3·mean)·E, v = 0.5·err + 0.5·v within ±0.02,
E += v within 0.8..2. So E settles where the exposed bright end sits at
0.8, moving at most 0.02 a frame (per frame: the port steps it at 1/60 s);
the frame shown uses the measurement before it; a new camera (the intro, a
restart) puts it back to 1. A dark evening frame comes out about 1.6 times
brighter.

The **glow** is a 256 × 256 buffer: each frame it takes the previous
frame's image × its alpha × 0.8·`LightBlur` (the `.atm` key; 0.7 during
nitro) plus 0.549 of itself, and 0.624 × a 4-tap blur of it is added to
the screen. It is weighted by what the materials write to alpha, which is 0
for most opaque programs, so in the port's picture it would add little.
`ExposureBias`, `ExposureLimits` and `ExposureEnable` are read but do
nothing on PC; the brightness option's gamma ramp is the identity at its
default (0.5).

Open: that the game runs these in a race at all (a view flag set in code
not traced; to read live). The port's frames with the exposure match the
game's video of arcade race 1 on the grid closely (mean luma 141 against
138, median 132 against 127, 95th percentile 252 against 241; 74, 66 and
150 without it). Port: `play::Exposure`, on in the game's races (it matches
the video; `engstrom --no-exposure` turns it off) while the flag's reading
is open; the glow is not ported.

### Brightness

The GRAPHICS page's BRIGHTNESS `b` (0..1, default 0.5) is a hardware gamma
ramp over everything on screen, menus too: for each 8-bit level `i`,
`ramp[i] = min((256·i)^g, 65535)` of 65535, with `g = 1 + (b − 0.5)·0.15`
(within 0.01..2). It is strong at the ends: at 1 the levels from 119
up are white; at 0 white comes out at 43 %. The game loads it only when
the slider has moved, so at 0.5 the screen is as drawn; it changes live
while the row has focus. The game does it only in full screen with a card
that can (a windowed game ignores the slider); the port does it always.
Port: `gfx::Device::setBrightness` (a last pass to the window); screenshots
are taken before it, as the game's are.

## Car glass (`Material_CarGlass`), read from its shaders

Vertex shader (`vs_1_1`):

- three directional lights plus ambient → diffuse colour;
- `dot(direction to camera, normal)`: how directly the glass faces the camera;
- the reflection vector → texture coordinate for an environment cube map;
- a distance fade from `C52_P8` (presumably `Start Fade` / `End Fade`).

Pixel shader (`ps_1_1`), with `t0` the glass texture, `t1` the environment,
`t2` the scratch texture:

```
t0.rgb  = lerp(c0.rgb, t0.rgb, t0.a)          ; material colour, texture details by alpha
t0      = sat(lerp(t0, t2, sat(t2.a * vertex alpha)))  ; scratches, all four channels
colour  = t0.rgb * diffuse * 2
opacity = lerp(c1.w, c0.w, facing)            ; fresnel: edge-on .. face-on
opacity = lerp(opacity, 1, environment.a)
colour  = lerp(colour, environment.rgb, (1 - t0.a) * opacity)  ; reflection
alpha   = opacity + t0.a (+ distance fade)    ; one variant uses a fixed 0.55
```

Techniques and states, decoded: `CarGlass` (used unless the GPU is a
Matrox) blends with source alpha / inverse source alpha, writes RGB only,
no depth writes, alpha test at 1; `CarGlassMatrox` is the same with the
fixed 0.55 alpha; `FFCarGlass` is a fixed-function fallback.

`c0` = (`Colour`, `Front Fresnel`), `c1.w` = `Side Fresnel`, and the fade
constants are confirmed from the Car Glass class
([material-programs.md](material-programs.md)).

So most of a car window's look is the environment reflection; the glass
underneath is dark and largely opaque (the 350Z's glass texture alpha
averages 151/255 over the windows). The scratches: no constant drives
them; the Scratch texture's own alpha × the vertex colour's alpha, which
is 0 in every shipped car mesh and raised by the damage
([damage.md](damage.md)), so a new car has none. Car paint's shader model 2
path does the same with its `Scratch & Reflect` texture (over the Paint
Work: rgb lerped, alpha + the share). The port implements all of the
above, with the environment from `FrameParams::environmentMap`.

Environment maps: tracks render theirs live (the second distance pass of
[`.d8g` objects](track.md#d8g-geometry-layers)); the menu scenes use fixed
cube maps in `textures.dat` (`garage_env`, `dealer_env`, `show1_env`,
`arcade_env`, `scrapyard_env`: 128×128 DXT4, i.e. premultiplied alpha, used
as is). Their colours are dark; the alpha marks bright spots (the garage's
light tubes), which the shaders use to boost the reflection. A front-end scene
reflects its atmosphere's `Envmap` cube (garage and rolling: `garage_env`;
showroom, dealer, scrapyard: `show1_env`, `dealer_env`, `scrapyard_env`;
none named: `arcade_env`), both its cars and its glass
(`scene::sceneEnvironment`).
