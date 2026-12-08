# Material programs

How a material's `Material Program` ([materials.md](materials.md)) becomes
shading. Each program loads one effect from `effects.dat`
([effects.md](effects.md)) and accepts its own set of `.pmd` keys.

**Status:** all 53 programs listed ([below](#all-programs)); Car Glass
understood end to end. **Open:** the other programs' handling of their keys,
the meaning of each flag bit, and how the shadow/night effect variants are
chosen.

## What a program declares

| Field | Meaning |
|---|---|
| Id | Program number (0x00 Car Body ... 0x34 Line Vert-Col ABlend) |
| Name | As written after `Material Program =` in `.pmd` files |
| Properties | The `.pmd` keys it accepts, each with a slot number, type and default |
| Texture slots | The texture keys it accepts, each with a slot number and default |
| Vertex data | What the mesh must carry: 1 position, 2 normal, 4 colour, 8 first UV, 0x10 second UV, 0x20 unknown |
| Flags | Below |

Property types: 2 number (distances, shininess, FPS), 3 fraction 0–1
(fresnel, opacity, Z-Bias), 4 TRUE/FALSE, 5 `R G B` colour, 7 playlist
(animation frames).

Flags: observations only, from which programs carry each bit (**Open:**
confirm in code).

| Bit | Programs that have it | Reading |
|---|---|---|
| `0x0001` | Car Body, Car Glass, Chrome | environment reflection |
| `0x0002` | Shiny Opaque, Shiny Unlit *, Building Opaque | probably a second "shiny" path |
| `0x0004` | every `ABlend` / `Alpha Blend` program, Car Glass, Glass | alpha blended |
| `0x0040` | all transparent kinds: blends, alpha tests, sprites, water, flares | drawn in the transparent pass |
| `0x0080` | every alpha-test program (`0x00c0`) | alpha tested |
| `0x0100` | blended programs (`0x0144`) | probably no depth writes |
| `0x0200` | Standard Opaque, Standard Alpha Test, Tarmac, Sea, Standard Fade-Out | receives shadows |
| `0x2000` | Specular, SpecMap, Coloured Spec, Car Body | specular |
| `0x0800` | Crowd Sprite, Tree-Sprite | sprite batching (guess) |

## The program classes

Each program finds its effect by name (e.g. `Material_CarGlass`) and
starts from its defaults. Each `.pmd` key's value is stored by its property
slot, with colours converted to 0–1 floats; before drawing, the program
binds its textures and uploads its values to shader constant registers.

Every effect shares one vertex-constant layout (`v_constants`, below), so a
class only needs to fill its own registers.

### Car Glass (`0x31`), decoded

| Slot | Key | Default | Goes to |
|---|---|---|---|
| 0 | `Side Fresnel` | 1.0 | pixel `c1.w` |
| 1 | `Front Fresnel` | 1.0 | pixel `c0.w` |
| 2 | `Base Opacity` | 0 | vertex `c52.w` |
| 3 | `Start Fade` | 0 | vertex `c52.x`; `c52.y` = 1 / (end − start) |
| 4 | `End Fade` | 0 | vertex `c52.z` |
| 5 | `Colour` | 0.5 grey | pixel `c0.rgb` |

Textures: stage 0 `Texture`, stage 1 the scene's environment cube map,
stage 2 `Scratch`. The shader that uses these is described in
[effects.md](effects.md). With the fade: `fade = saturate((distance −
start) / (end − start))`, and the glass's opacity gains
`fade + (1 − fade) × base opacity`.

### Car Body (`0x00`), decoded

It uses two effects, `Material_CarBody_Paint_NoReflect` and
`Material_CarBodyBase`.

| Slot | Key | Stored / derived |
|---|---|---|
| 0 | `Car Colour` | base colour; **× 0.8 when `Metallic` is TRUE** |
| 1 | `Side Fresnel` | pixel `c2.w`, vertex `c52.w` |
| 2 | `Front Fresnel` | pixel `c1.w` |
| 3 | `Metallic Colour` | pixel `c1.rgb` when metallic, else 0 |
| 4 | `Pearlescent Colour` | vertex `c53.rgb` |
| 5 | `Metallic Shininess` | specular exponent |
| 6 | `Pearlescent Shininess` | vertex `c53.w` |
| 7 | `Metallic` | switches the two rules above |
| 8 | `Double-sided` | culling off |
| 9 | `Z-Bias` | stored as `round(z-bias × 16)`: Direct3D 8-style depth bias 0–16 |

Base colour goes to pixel `c2.rgb` and vertex `c52.rgb`. Texture slot 0
is `Paint Work`, slot 1 `Scratch & Reflect`; the scene's environment cube
is bound as well.

`Material_CarBodyBase`'s vertex shader computes:

- **pearlescent shift**: colour = `lerp(pearlescent, base,
  pow(facing, pearlescentShininess))` (`lit` on the facing term), so the
  paint shows its base colour face-on and the pearlescent colour at glancing
  angles;
- **specular** from light 1 (power `c39.w`), which the pixel shader
  multiplies by the metallic colour;
- **hemispheric ambient** between `cAmbientColour` and `c55` by the normal's
  height (the game sets `c55` to 0);
- the reflection vector and facing term for the fresnel-weighted reflection.

Texture stages, from the two shader paths:

- shader model 1.1 (`Material_CarBodyBase`): `t0` is only a coordinate (the
  reflection vector, not sampled); `t1` is `Paint Work` (laid over last, by
  its alpha); `t2` is `Scratch & Reflect`, sampled with the mesh UV: a baked
  reflection whose colour is added by the fresnel and whose alpha raises it
  (`fresnel + 4 × t2.a × fresnel`).
- shader model 2.0 (`Material_CarBody_Paint_NoReflect`, ps_2_x): `s0`
  `Paint Work`, `s1` scratches, `s2` the **environment cube map**, `s3` the
  cloud-shadow texture (`cloudcast.dds`), `s4` flake noise
  (`perturbSampler`: the effect's own `Sinus` texture, `noise2_DXT1.dds` of
  `effects.dat`, a 64 x 64 DXT1; wrapped, linear, no mip filter, so only
  its first level is read). The cube is
  sampled along the reflection vector perturbed by `(noise(uv × 32) − 0.5) ×
  0.04`; fresnel = `lerp(side, front, facing)`, raised to
  `sat(f + sat(env.a × f × 4))`; colour = `2 × paint × light + env × fresnel
  × light + metallic × specular`, then the `Paint Work`/scratch layer by its
  alpha. `light` is the vertex light times the cloud shadow
  (`cloud.g × 0.7 + 0.5`).

The viewer implements the pearlescent shift, the metallic highlight, the
`Paint Work` overlay and the shader model 2.0 reflection with the fresnel
boost, reflecting the menu's `garage_env.dds` cube. The cloud shadows are applied as on
the roads (effects.md, "Tarmac"). A car look's paint sets the shininess values from the palette's 0–1
"shineyness" ([car-defs.md](car-defs.md)); the scratches by the damage ([effects.md](effects.md)).

### Standard Opaque (`0x03`): the shader

Its key handling isn't decoded yet; its effect `Material_StdOpaqueShad` is.
The shader model 1.1 path:

- vertex shader: reads position, normal, UV0 and UV1 only (**not** the
  vertex colour, which track geometry carries anyway). Diffuse =
  sum over three directional lights of `max(N·L, 0) × colour`
  (`c26`–`c31`); UV0 and UV1 pass through.
- pixel shader: `colour = 2 × texture(UV0) × (diffuse × shadowMap(UV1) + c0)`,
  alpha from the texture, with `c0` the ambient colour.

So track surfaces are lit at run time, and the second UV set addresses the
shadow maps (`_shadowMaps.txb`, [track.md](track.md)). The shader model 3.0
path adds cloud shadows (`cloudcast.dds`), detail noise and fog.

### Building Opaque (`0x2a`) at night: the shader

`Material_BuildingOpaqueNight`: vertex light = three lights + ambient
(`c25`), clamped to 0..1 as vertex colours are; UV0 for the texture, UV0 ×
`c38` for the `Night-Light` texture, where `c38` holds 1 / `Light-Tile-X`,
1 / `Light-Tile-Y` (the program stores the reciprocals, a 0 counting as
1), so the map is tiled uv / Light-Tile. Pixel (`BuildingOpaqueNight2b`,
what a shader model 3 card runs): `saturate(lerp(nightLight, 2 × texture ×
light, texture.a)) × (noise.a + 0.6)`, the noise effects.dat's
`noise2_64_DXT3` at uv × 0.2; so windows (texture alpha 0) show the unlit
night-light map, in patches. Alpha out = `(1 − texture.a) × nightLight.b ×
3`, presumably feeding a glow pass. Implemented as
`Shading::BuildingNight`, without the glow.

### Track programs: what their effects do

Decoded from the programs' property handling and their effects' shader
model 3 techniques (the research notes). "Lights" is the three lights by
the normal, clamped to 0..1 wherever they arrive as a vertex colour;
"ambient" the atmosphere's AmbientColour / 511; the alpha test is the
device's ≥ 128 / 255 for every program. Ported in `TrackModel::material`
as `gfx::Lighting` and blend modes.

| Program | What it draws |
|---|---|
| Anim Alpha-Add (`0x21`) | The texture added as it is (ONE, ONE, colour and alpha), both sides, no depth writes, no fog. Frame = the scene time × FPS; with a playlist, its entry at frame mod its length; the cell = that mod X-Cells × Y-Cells. Playlist items are 1-based; `a-b` plays a..b up or down, `a*k` plays a k times, an item starting at 0 adds nothing (no shipped list uses `-` or `*`) |
| Standard Alpha Test (`0x05`) | `2 × texture × (lights × shadow + ambient)` with the instance's shadow map, or without one `2 × texture × (lights + ambient)`; alpha-tested; culled only when Single-sided. At night a shadowed instance draws `texture × shadow` (the night effect's name is not read in the code: probable) |
| Standard Fade-Out (`0x20`) | Alpha blended (RGB only, no depth writes, no alpha test): `2 × texture × (lights + ambient)`, alpha = texture alpha × `1 − (d − Fade Start) / (Fade End − Fade Start)` clamped, `d` the view depth (cm along the camera's forward axis). No shadow map |
| AmbientLit (`0x26`) | `2 × texture × saturate(ambient × Ambient 4x Mult / 64)` per channel; alpha-tested, both sides; no lights |
| Specular Opaque (`0x06`) | `2 × texture × saturate(ambient + lights + s × spec) + saturate(s × Specular Highlight / 255)`, `s` the Blinn highlight of light 1 (half vector between the view and the light) to the power Shininess, none where the surface faces away from the light; `spec` = Specular Colour × light 1's colour / 511. No shadow map |
| Shiny Opaque (`0x18`) | The static environment cube along the reflected view: `f = saturate(facing × Front + (1 − facing) × Side)`, `k = saturate((f + saturate(4 × env.a × f)) × (1 − texture.a))`, colour = `saturate(k × env + (1 − k) × 2 × texture × saturate(ambient + lights))`. Its Z-Bias is never read; no shadow map |
| Shiny Unlit Opaque (`0x27`) | `texture × env` (the static cube along the reflected view), no depth writes; the fresnel keys unused |
| Chrome (`0x1a`) on tracks | The cars' chrome formula, reflecting the frame's environment cube (the cars' live one, else the static one); its Z-Bias is never read |
| Building Opaque (`0x2a`) by day | `BuildingOpaque2b`: the lit texture (`2 × texture × saturate(ambient + lights)`) mixed with the static cube by `(1 − texture.a) / 2`, the reflection's direction moved by `(noise × 2 − 0.5) × 0.012` (noise at uv); then × `noise.g × 0.12 + 0.94` (noise at uv × 8) and × the cloud shadows `cloud.g × 0.7 + 0.5` (read at the cloud uv + red × 0.05); alpha = env.a × `(1 − texture.a) / 2` ([effects.md](effects.md#building-glass)) |
| Sea (`0x30`) | An instance with a shadow map draws `sea2b` by day, which ignores the scroll and tile keys: `T` = the scene's seconds / 32; noise `n1` at uv + (0, 1.01 T) and `n2` at 3.5 uv + T (0.21, 1.581); `w = 0.4 (saturate(n1.rg) − 0.5)(n2.rg − 0.5)`; `N' = normalize(N + 104 (w.x, 0, w.y))`; the frame's cube along the reflection − 0.05 N' mixed with the (unscrolled) texture by `k = (1 − N'.y) × facing³`, × (shadow map at uv1 + 0.1 N'.xz + ambient / 255), × `(0.6 c + 0.2)` with `c` the noise's green at the cloud projection + 0.1 N'.xz (× N'.y); alpha its blue. One without draws `SeaNoShadow`: the texture twice (uv0 + frac(t × scroll 1), uv0 × tile + frac(t × scroll 2), frac truncating), `a = sat(t0 t1)`, `b = sat((1 − t0)(1 − t1))`, `m = sat(a (1 − b) + (1 − a) a)`, `m = m² + (1 − m) × ZenithColour / 511`, plus `sat((2 N·H − 1) × both alphas) × sat(2 × light 1's colour / 511)` with H between the view and the sun (the game reads it from a 128² cube it fills at start-up); alpha 0. At night an instance with a shadow map takes the same × the shadow map (the effect's name probable). Ported as `gfx::Shading::Sea` |

### Building (`0x0a`): the front end's windows

Not Building Opaque: no route uses it; seven materials in mesh.dat do (the
garage's `don_window`, `don_window1`, `don_windowdirt`, the scrapyard's
`scrap_doors1`; two hotel window materials and one more that no mesh
uses). Its keys are stored as Side Fresnel and Front Fresnel (pixel
`c1.w`, `c0.w`), Opacity (`c0.z`), Fade Start and Fade End × 0.8 (vertex
`c52`), Light-Tile as 1 / value (0 counting 1). By day (no front-end
atmosphere has Night) it draws `Material_Building`, shader model 1.1:
alpha blended (SRCALPHA, INVSRCALPHA, RGB only), no depth writes, no alpha
test, fogged, culled as the opaque programs; colour as Shiny Opaque
(`saturate(lerp(2 × texture × saturate(ambient + lights), env, k))`, `k`
from the fresnel between Side and Front and the environment's alpha where
the texture's alpha is below 1), the environment being the scene's (its
atmosphere's `Envmap`); alpha = `lerp(lerp(Opacity, 1, f), 1,
texture.a)`, `f` rising from 0.8 × Fade Start to 0.8 × Fade End of view
depth. So the garage's windows (texture alpha 0) are the lit glass at
half opacity face-on and mostly the reflection edge-on. At night it would
draw the Night-Light map (probably `Material_BuildingNight`). Ported in
`scene::PropModel` as `gfx::Lighting::Window`.

Cloud Sprite (`0x25`) is used by no track or model: the skies' clouds are
Unlit ABlend, Standard Alpha Blend, Anim Alpha-Add, Standard Alpha Test and
Constant Colour meshes.

### Animated track programs (viewer's reading)

Implemented from the properties alone; the programs' own handling isn't decoded yet:

| Program | Properties used | Viewer |
|---|---|---|
| Sea (`0x30`) | `U-Scroll1`, `V-Scroll1`, `U-Scroll2`, `V-Scroll2`, `U-Tile`, `V-Tile` | Its looks above |
| Water (`0x2e`) | `U-Tile`, `V-Tile` | Tiled |
| Unlit Sign Scroll (`0x12`) | `X-Speed`, `Y-Speed` | Scrolling |
| Unlit Sign Anim (`0x13`), Anim Alpha-Add (`0x21`) | `X-Cells`, `Y-Cells`, `FPS`, `Playlist` | Cells of the texture shown in playlist order (1-based cell numbers, e.g. `1 1 1 2 3 4 3 2 ...`; Anim Alpha-Add's decoded above) |
| Crowd Sprite (`0x23`), Crowd Sprite Anim (`0x2f`) | `X-Cells`, `Y-Cells`, `Part`, `Min-FPS`, `Max-FPS`, `Ambient-Multiplier` | Each spectator's own cell and frame rate from its vertex colour (below) |

Not implemented: Tree-Sprite's sprites and wind, the Sea's second layer,
water opacity and noise.

### Chrome (`0x1a`), decoded

Material_Chrome (vs_1_1 + ps_1_1): stage 0 the environment cube along the
view reflected about the normal, stage 1 the texture (uv0); the vertex
colour is the three lights plus the ambient. Pixel:
`2 × lerp(env × Colour, texture × light, texture.a)`, alpha the texture's.
The cars' mirror glass is Chrome (`mesh\mats\mirror.pmd`, Colour white,
texture `alpha2`): it shows the environment map, not a rear view. The port:
`gfx::Shading::Chrome` on car materials (the track's Chrome objects still
draw as plain textures).

### Crowd Sprite (`0x23`) and Crowd Sprite Anim (`0x2f`), decoded

Every quad's four corners
share one vertex colour, R, G, B and alpha each a random byte 0..254 [data];
all crowd sheets are 4 × 4. `Part` (0, 1 or 2) picks which colour channel
`ch` holds the spectator's cell (it also pushes the sprite 4·Part cm along
the camera's direction, not ported). With X, Y the cells:

- static: column = floor(alpha · X), row = floor(ch · Y);
- animated: column = floor(ch · X); rate = Min-FPS + alpha · (Max-FPS −
  Min-FPS); k = floor(2 · fract(rate · t / 2Y) · Y); row = k below Y, else
  2Y − 1 − k: the rows 0..Y−1..0 each held 1/rate s (t the scene's clock,
  seconds GUESS).
- uv = (uv0 + (column, row)) / (X, Y); the quad grows from its anchor along
  the camera's level right axis and straight up by the second UV set × the
  model's scale.
- colour = 2 × texture × saturate(ambient × Ambient-Multiplier (0: 1)),
  alpha test at 128, both sides.

The port: `gfx::Shading::Crowd`.

### Tree-Standard (`0x1e`), decoded

**Properties**: the colours Diffuse 2x Min/Max (byte / 128) and Ambient
4x Min/Max (byte / 64) are kept as Min and Max − Min (Min is added back
before a new Min is set). The magnitudes × 0.01 make a min and a max vector
(XZ for x and z, Y for y); Min/Max Speed are radians a second. Each change
rebuilds the wind table: for each of 4 vectors, per axis a magnitude, a
speed and a phase, each `rand()` / 32767 between its bounds (phases × 2π).

**Before drawing**: c52..c55 = Diffuse Min, Diffuse Max − Min, Ambient Min,
Ambient Max − Min; c56..c59 = the 4 sway vectors, each component sin(t ×
speed + phase) × magnitude, t the scene clock.

**Per object**: c40 (`C_VSC_RANDOM`) holds four `rand()` / 32767 weights
drawn for each instance as its track layer loads and uploaded with its draw,
for effects with the `USERANDOM` annotation (both tree effects).

**Shader** (`material_treestandard.fxo`, vs_1_1, fixed-function pixel stage):

    weights w = c40;  vertex v0 (model space), colour v1 (a weight per axis)
    v0' = v0 + |v0| · v1.rgb · (w.x c56 + w.y c57 + w.z c58 + w.w c59)
    oD0 = Σ lights max(n·−L, 0) · colour · (c52 + w.x c53) + ambient · (c54 + w.y c55)   (clamped to 1)
    colour = 2 · texture · oD0 (MODULATE2X), alpha = texture's; alpha test 128, no culling, no shadow map

In the shipped data only one Tree-Standard material sways (four palms on
Angel SuperSpeedway's main straight: XZ 5–10, Y 0–1, speed 0–1); every
other one has all
magnitudes 0, so its trees stand still but still take the object's
lighting. Port: `scene::TreeWind`, `gfx::Shading::Tree`.

### Tree-Sprite (`0x1f`), decoded

The same properties, wind table, lighting and pixel stage as Tree-Standard;
its own vertex shader (`material_treesprite.fxo`). Its vertices are the
sprites' anchor points, with the corner offsets in the second UV set:

    w   = v1 + c40 − 1                                   per-vertex weights (colour + the object's)
    p   = v0 + |v0| · (w.x c56 + w.y c57 + w.z c58 + w.w c59)
    P   = model-to-world(p) + c41 · uv1.x · c3.y + c42 · uv1.y · c3.y
    oPos = (world-to-clip(P).xy, model-to-clip(v0).zw)   the depth is the anchor's

c41/c42 (`C_VSC_SPRITE_X/Y`): with F the camera's forward
axis, c41 = normalize(F.z, 0, −F.x), its level right axis, and c42 =
normalize(F × c41). c3 is `cModelScale` (uploaded with the instance; taken
as the instance's vertical scale, GUESS: 1 for unscaled ones). Port:
`gfx::DrawCall::Tree::sprite`.

## Shared vertex constants (`v_constants`)

Identical in all 74 effects:

| Registers | Name | Meaning |
|---|---|---|
| c0–c2 | `cModel2World` | 3×4 model → world |
| c3 | `cModelScale` | |
| c4–c6 | `cNormal2World` | 3×3 normal transform |
| c7–c9 | `cWorld2View` | |
| c10–c13 | `cView2Clip` | projection |
| c14–c17 | `cWorld2Clip` | |
| c18–c21 | `cModel2Clip` | model → clip (`c21` = row giving view depth, used for fog) |
| c22, c23 | `C_VSC_2DVP_SCALE`, `_OFFSET` | 2D viewport |
| c24 | `C_VSC_NUMBERS` | constants (`.x` 1, `.w` 0 as used) |
| c25 | `cAmbientColour` | |
| c26–c31 | `cLight1`–`cLight3` | colour, direction pairs |
| c32 | `cCameraPosition` | |
| c33 | `C_VSC_CAMERA_DIRECTION` | |
| c34 | `C_VSC_SPECULAR_COLOUR` | |
| c35–c38 | `C_VSC_TEXOFFSET0/1`, `C_VSC_TEXSCALE0/1` | UV animation |
| c39 | `C_VSC_SPECULAR_POWER` | |
| c40 | `C_VSC_RANDOM` | |
| c41, c42 | `C_VSC_SPRITE_X`, `_Y` | |
| c43, c44 | `C_VSC_DIRLIGHT1_XAXIS`, `_YAXIS` | |
| c45 | `cTime` | |
| c46–c49 | `cCloudProject` | cloud shadow projection |
| c50 | `cFogColor` | |
| c51 | `cFogDensity` | |
| c52–c59 | `C_VSC_USER[8]` | per program (Car Glass: fade) |
| c60 | `C52_P8` | |

## All programs


| Id | Program | Vertex data | Flags | Properties (slot: key) | Textures |
|---|---|---|---|---|---|
| `0x00` | Car Body | position, normal, colour, uv0 | `0x2001` | 0: Car Colour; 1: Side Fresnel; 2: Front Fresnel; 3: Metallic Colour; 4: Pearlescent Colour; 5: Metallic Shininess; 6: Pearlescent Shininess; 7: Metallic; 8: Double-sided; 9: Z-Bias | Paint Work; Scratch & Reflect |
| `0x01` | Vertex Coloured | position, normal, colour | `0x0044` | — | — |
| `0x02` | Constant Colour | position +0x20 | `0x0000` | 0: Colour | — |
| `0x03` | Standard Opaque | position, normal, uv0, uv1 +0x20 | `0x0200` | 0: Double-sided; 1: Z-Bias | Opaque Texture |
| `0x04` | Standard Alpha Blend | position, normal, uv0 +0x20 | `0x0144` | 0: Z-Write; 1: Disable Fog; 2: Z-Bias | Alpha Texture |
| `0x05` | Standard Alpha Test | position, normal, uv0, uv1 +0x20 | `0x02c0` | 0: Single-sided; 1: Z-Bias | Alpha Test Texture |
| `0x06` | Specular Opaque | position, normal, uv0 +0x20 | `0x2000` | 0: Shininess; 1: Specular Colour; 2: Specular Highlight; 3: Double-sided; 4: Z-Bias | Opaque Texture |
| `0x07` | 2-Texture Modulate | position, normal, uv0 | `0x0000` | 0: X-Scale; 1: Y-Scale | Base Texture; Detail Texture |
| `0x08` | 2-Texture Modulate Specular | position, normal, uv0 | `0x2000` | 0: X-Scale; 1: Y-Scale; 2: Shininess; 3: Specular Colour; 4: Specular Highlight | Base Texture; Detail Texture |
| `0x09` | Glass | position, normal, uv0 +0x20 | `0x0146` | 0: Side Fresnel; 1: Front Fresnel; 2: Z-Bias | Texture |
| `0x0a` | Building | position, normal, uv0 | `0x0422` | 0: Side Fresnel; 1: Front Fresnel; 2: Opacity; 3: Fade Start; 4: Fade End; 5: Light-Tile-X; 6: Light-Tile-Y | Texture; Night-Light |
| `0x0b` | Tarmac | position, normal, uv0, uv1 | `0x0200` | 0: Shininess; 1: Specular Colour; 2: Specular Highlight; 3: Mask Alpha PS2 | Base Texture |
| `0x0c` | Grass | position, normal, uv0 | `0x0000` | — | Grass Texture |
| `0x0d` | Sprite (Unlit) | position, colour, uv0, uv1 | `0x0048` | 0: X-Cells; 1: Y-Cells; 2: FPS; 3: Playlist | Texture |
| `0x0e` | Unlit Opaque | position, uv0 | `0x0000` | 0: Double-sided | Texture |
| `0x0f` | Unlit ABlend | position, uv0 | `0x0144` | 0: Disable Fog | Texture |
| `0x10` | Sprite (Lit) | position, normal, uv0, uv1 | `0x0048` | 0: X-Cells; 1: Y-Cells; 2: FPS; 3: Playlist | Texture |
| `0x11` | Light Flare | position, colour, uv0, uv1 | `0x0068` | 0: X-Cells; 1: Y-Cells; 2: FPS; 3: Playlist; 4: Z-Offset | Texture; Light Flare |
| `0x12` | Unlit Sign Scroll | position, uv0 | `0x0000` | 0: X-Speed; 1: Y-Speed | Texture |
| `0x13` | Unlit Sign Anim | position, uv0 | `0x0000` | 0: X-Cells; 1: Y-Cells; 2: FPS; 3: Playlist | Texture |
| `0x14` | Vert-Col Opaque | position, colour, uv0 | `0x0000` | — | Opaque Texture |
| `0x15` | Vert-Col Alpha Test | position, colour, uv0 | `0x00c0` | — | Alpha Test Texture |
| `0x16` | Vert-Col Alpha Blend | position, colour, uv0 | `0x0144` | 0: Additive | Alpha Texture |
| `0x17` | Vert-Col 2-Texture | position, colour, uv0 | `0x0000` | 0: X-Scale; 1: Y-Scale | Base Texture; Detail Texture |
| `0x18` | Shiny Opaque | position, normal, uv0 | `0x0002` | 0: Side Fresnel; 1: Front Fresnel; 2: Z-Bias | Texture |
| `0x19` | Vertex Coloured Unlit | position, colour | `0x0044` | — | — |
| `0x1a` | Chrome | position, normal, uv0 | `0x0001` | 0: Colour; 1: Z-Bias | Texture |
| `0x1b` | Coloured Spec Opaque | position, normal, uv0 | `0x2000` | 0: Colour; 1: Specular Colour; 2: Specular Highlight; 3: Shininess; 4: Z-Bias | Texture |
| `0x1c` | Coloured Spec ABlend | position, normal, uv0 | `0x2004` | 0: Colour; 1: Specular Colour; 2: Specular Highlight; 3: Shininess; 4: Additive | Texture |
| `0x1d` | Unlit ATest | position, uv0 | `0x00c0` | — | Texture |
| `0x1e` | Tree-Standard | position, normal, colour, uv0 | `0x00c0` | 0: Diffuse 2x Min; 1: Diffuse 2x Max; 2: Ambient 4x Min; 3: Ambient 4x Max; 4: Min XZ Magnitude; 5: Max XZ Magnitude; 6: Min Y Magnitude; 7: Max Y Magnitude; 8: Min Speed; 9: Max Speed | Texture |
| `0x1f` | Tree-Sprite | position, normal, colour, uv0, uv1 | `0x08c8` | 0: Diffuse 2x Min; 1: Diffuse 2x Max; 2: Ambient 4x Min; 3: Ambient 4x Max; 4: Min XZ Magnitude; 5: Max XZ Magnitude; 6: Min Y Magnitude; 7: Max Y Magnitude; 8: Min Speed; 9: Max Speed | Texture |
| `0x20` | Standard Fade-Out | position, normal, uv0, uv1 | `0x0260` | 0: Double-sided; 1: Fade Start; 2: Fade End | Texture |
| `0x21` | Anim Alpha-Add | position, uv0 | `0x0060` | 0: X-Cells; 1: Y-Cells; 2: FPS; 3: Playlist | Texture |
| `0x22` | Blurred Shadow | position, colour, uv0 | `0x0144` | 0: Offset | Shadow Texture |
| `0x23` | Crowd Sprite | position, colour, uv0, uv1 | `0x0848` | 0: X-Cells; 1: Y-Cells; 2: Part; 3: Ambient-Multiplier | Texture |
| `0x24` | Fade To Const Colour | position, colour, uv0 | `0x0144` | 0: Colour; 1: Additive | Texture |
| `0x25` | Cloud Sprite | position, uv0, uv1 | `0x0068` | — | Texture |
| `0x26` | AmbientLit | position, uv0 | `0x00c0` | 0: Ambient 4x Mult | Texture |
| `0x27` | Shiny Unlit Opaque | position, normal, uv0 | `0x0002` | 0: Side Fresnel; 1: Front Fresnel | Texture |
| `0x28` | Shiny Unlit ATest | position, normal, uv0 | `0x00c2` | 0: Side Fresnel; 1: Front Fresnel | Texture |
| `0x29` | Sky | position, colour | `0x0044` | — | — |
| `0x2a` | Building Opaque | position, normal, uv0 | `0x0002` | 0: Side Fresnel; 1: Front Fresnel; 2: Light-Tile-X; 3: Light-Tile-Y | Texture; Night-Light |
| `0x2b` | Specular ATest | position, normal, uv0 | `0x20c0` | 0: Shininess; 1: Specular Colour; 2: Specular Highlight; 3: Double-sided | Opaque Texture |
| `0x2c` | SpecMap Opaque | position, normal, uv0 | `0x2000` | 0: Shininess; 1: Specular Colour; 2: Specular Highlight; 3: Double-sided | Opaque Texture; Specular Map |
| `0x2d` | SpecMap ATest | position, normal, uv0 | `0x20c0` | 0: Shininess; 1: Specular Colour; 2: Specular Highlight; 3: Double-sided | Opaque Texture; Specular Map |
| `0x2e` | Water | position, normal, colour, uv0 | `0x0060` | 0: Front-Opacity; 1: Side-Opacity; 2: U-Tile; 3: V-Tile | Texture; Noise |
| `0x2f` | Crowd Sprite Anim | position, colour, uv0, uv1 | `0x0848` | 0: X-Cells; 1: Y-Cells; 2: Part; 3: Min-FPS; 4: Max-FPS; 5: Ambient-Multiplier | Texture |
| `0x30` | Sea | position, normal, uv0, uv1 | `0x0200` | 0: U-Scroll1; 1: V-Scroll1; 2: U-Scroll2; 3: V-Scroll2; 4: U-Tile; 5: V-Tile | Texture |
| `0x31` | Car Glass | position, normal, uv0 +0x20 | `0x0145` | 0: Side Fresnel; 1: Front Fresnel; 2: Base Opacity; 3: Start Fade; 4: End Fade; 5: Colour | Texture; Scratch |
| `0x32` | Line Textured Opaque | position, uv0 | `0x0010` | — | Line Texture |
| `0x33` | Line Textured ABlend | position, uv0 | `0x0014` | — | Texture |
| `0x34` | Line Vert-Col ABlend | position, uv0 | `0x0014` | — | — |
