# Rendering audit

What the game draws on a track, and how much of it the port draws. Kept up
to date as each piece is decoded and ported; the [roadmap](../ROADMAP.md)
tracks milestones, this page tracks shaders and effects one by one.

Sources: the material programs ([material-programs.md](../formats/material-programs.md)),
their effects in `effects.dat` ([effects.md](../formats/effects.md)), the
particle effects in `effectsdefs_*.txt`, and the tracks' `.dlh` node files
([track.md](../formats/track.md)).

Status: **done** (decoded and ported), **partial** (ported with named parts
missing), **missing** (not drawn or drawn as plain texture), **hidden**
(left out on purpose until it can be drawn right).

## Material programs on tracks

Every program the 9 tracks use, by instances across all routes' layers
(objects × placements), counted with `tools/track.py`'s readers.

| Program | Name | Instances | Status | What the game does that the port does not |
|---|---|---|---|---|
| `0x03` | Standard Opaque | 16 496 | done | (lit, shadow map) |
| `0x21` | Anim Alpha-Add | 8 613 | done | added as it is (ONE, ONE), both sides, unfogged; the cell modulo the sheet; the playlist's `a-b` and `a*k` (no shipped list uses them); the frame count truncated, the scene clock in seconds |
| `0x05` | Standard Alpha Test | 7 855 | done | the lights clamped then the ambient, the shadow map (it has one where the instance does); at night a shadowed instance is the texture x the map (the night effect's name is probable). Where the game applies its Z-Bias open |
| `0x23` | Crowd Sprite | 7 669 | done | each spectator's cell from its colour, camera-facing (`Shading::Crowd`) |
| `0x2a` | Building Opaque | 6 196 | done | by day the static environment's reflection along a noise-rippled view, the noise's colour variation and the cloud shadows; at night the windows (uv / Light-Tile, 0 counting 1) and the noise's patches ([effects.md](../formats/effects.md#building-glass)). Its Side/Front Fresnel keys only reach the SM1.1 technique (the SM2 shader reads constants nothing sets: 0 at run time) |
| `0x13` | Unlit Sign Anim | 4 477 | done | |
| `0x0e` | Unlit Opaque | 4 234 | done | |
| `0x12` | Unlit Sign Scroll | 4 066 | done | |
| `0x02` | Constant Colour | 2 450 | done | (overhead wires) |
| `0x0b` | Tarmac | 2 040 | done | `road3` ported (noise, highlight, ambient, moving cloud shadows), and the night's; the technique the game picks settled (below) |
| `0x1f` | Tree-Sprite | 1 943 | done | camera-facing sprites (before: their leaves collapsed to points), sway and per-object lighting; cModelScale taken as the instance's vertical scale |
| `0x1e` | Tree-Standard | 1 911 | done | wind sway and per-object lighting; only one material in the game sways (Angel SuperSpeedway) |
| `0x26` | AmbientLit | 1 766 | done | 2 x texture x saturate(ambient x Ambient 4x Mult / 64), alpha-tested, both sides |
| `0x2f` | Crowd Sprite Anim | 1 701 | done | cheering: per-spectator rate between Min and Max FPS, rows ping-pong |
| `0x1d` | Unlit ATest | 1 641 | done | |
| `0x04` | Standard Alpha Blend | 869 | done | |
| `0x20` | Standard Fade-Out | 632 | done | alpha blended, faded from Fade Start to Fade End of view depth; lit as Standard Alpha Test, no shadow map |
| `0x30` | Sea | 149 | done | an instance with a shadow map draws `sea2b` by day (a noise-rippled normal, the frame's environment, the shadow map; the scene's seconds / 32), at night the shadowed night effect (the effect's name probable); one without draws `SeaNoShadow` (two scrolled layers, the zenith colour, a highlight towards the sun). Whether `sea2b` is fogged (left by the draw before) open |
| `0x18` | Shiny Opaque | 132 | done | the static environment by a fresnel between Side and Front where the texture's alpha is below 1, over the clamped light; its Z-Bias is never read. Its cull mode (left by the draw before) open |
| `0x1a` | Chrome | 122 | done | as the cars' chrome, reflecting the frame's cube (the static one when there is none); its Z-Bias is never read. Its cull mode open |
| `0x0f` | Unlit ABlend | 98 | done | |
| `0x06` | Specular Opaque | 53 | done | light 1's highlight in Specular Colour inside the clamp, x Specular Highlight after it; no shadow map. Where the game applies its Z-Bias open |
| `0x2e` | Water | 9 | done | the wet races' puddles: a mirrored render of the scene, rippled by noise, faded in by the road's wetness |
| `0x27` | Shiny Unlit Opaque | 6 | done | the texture x the static environment, no depth writes |

Cars (Car Body, Car Glass) are covered in material-programs.md; the
remaining programs are not used by tracks.

### Tarmac (`0x0b`)

`Material_Tarmac` has six techniques by shader tier (CLASSIFICATION
`0x10000` fixed function, `0x20000` shader model 1.1, `0x40000` 2.0
`road2`/`road2a`/`road2b`, `0x80000` 3.0 `road3`); the night and
no-shadow variants are separate effects (`Material_TarmacNight`,
`Material_TarmacNoShadow`), chosen by the game (no
shadows → NoShadow, night → Night, else Tarmac). The port follows `road3`,
whose formula `road2` shares (effects.md, "Tarmac"). The tier is the
game's choice too: the game takes the last
technique the device allows, a technique being allowed when its
CLASSIFICATION meets the device's shader classes, as the game reads them
from the device's capabilities: 0x10000 fixed function, 0x30000 with pixel shaders 1.x,
0x70000 with 2.0, 0xF0000 with 3.0, capped by the registry's `Shaders`
(JuicedConfig; absent: no cap). Any shader model 3 card with `Shaders` 3
gets `road3`, as the port draws it; the 1.1 technique's doubled light is
only seen on shader model 1 cards. At night the
port draws `Material_TarmacNight`'s `road3` (effects.md, "Tarmac").

## Effects

| Effect | Where it comes from | Status |
|---|---|---|
| Rain streaks `rain1` | wet races, the camera | done |
| Rain splashes `rainsplash1` | wet races, the camera | done (animation at 60 game frames a second) |
| Screen drops `rainblob1` (`rainsmear`) | wet races, the camera | done (SMEAR), 0 in tunnels (`game::TrackZones`) |
| Puddles (Water) | `*_puddles` layers, wet | done: the mirrored track, sky and light streaks (the game puts no cars in it), brightened by 1 + 4 × the alpha each material writes |
| Wheel spray `wet_Tarmac` | wet surfaces, per wheel | done (with the puddle map under the wheel) |
| Skid smoke, dust, sparks, flakes | surfaces and collisions | skid smoke done (`skid_Tarmac`, `skid_sand`; the crash smoke term open); scrape and crash sparks, smoke and flakes done (SPARKS) |
| Exhaust, nitro flames | cars | done: the nitro's SPARKS fountain and flame meshes (`exhaust_flame`) |
| Heat haze `Heat_Haze` | cars, made with their other effects when the race loads | missing |
| Drain steam `steam` | `effect_steam` nodes in `.dlh` (Engstrom District, 8 vents) | done (SMOKE; the ground map choosing lit/shade colour not decoded) |
| Chimney smoke `Chim_Smoke` | effect definition | missing: placement not found yet |
| Leaves `Leaves` / litter `Litter` | patches along the FAST line when the race loads, by district | done (all drawn, unlike the game's half; shaded by the `.sqh` light map) |
| Ambient aircraft and van | `effect_helisound`, `effect_jetsound`, `effect_bisound`, `effect_vansound` nodes | done (the sounds follow their aircraft; `Vansound` is `silence` at volume 0, mute in the game too) |
| Light flares | `*_FLARE.dlh` light nodes (22 LIGHTFLARE setups) | flares, env-map reflections and wet-road streaks done (over the scene; the flares faded by the 32×32 occlusion test, read from the depth buffer) |
| Ground rush | dry races, the camera (`ground_rush_street`, `ground_rush_scrub`) | inert in the PC game (its update is a stub); the Xbox game's drawn with `--xbox-effects` |
| Moving cloud shadows | `cloudcast.dds` in Tarmac and car paint | done (roads × (g 0.7 + 0.5) 1.25, paint × (g 0.7 + 0.5)) |
| Car reflections | car paint and glass | done (live cube map) |
| Skid marks `tracks_tarmac`/`tracks_base`/`tracks_sand`/`tracks_grass` | TRACKS class, per wheel: marks left on the surface (1000 points) | done (not yet seen on screen against the game) |
| Nitro flame `nitro` | SPARKS class, the exhaust | done (SPARKS and the `exhaust_flame` mesh) |
| Wheel sand / dust `wheel_sand` | SPARKS class, wheels off-road | done (and `wheel_spray` in the wet) |
| Wheelspin smoke `wheelspin_tarmac` | SMOKE (WHEELSPIN) | none: the definition is commented out; the WHEELSPIN records of surfaceeffects.txt are the skid sounds |
| Ambient aircraft models | `.dlh` meshes on splines (blimp, helicopters, planes) | done (spline movers; their lights follow; propellers and rotors spin) |
| Car drop shadow and neon underglow | a ground decal per car on the collision mesh, made with the car | done (the damage flicker too; the car light level for the neon's day dimming and the player's neon part open) |
| Car light flares | `LIGHTFLARE_*` keys in the cars' `.boh` files | done (head- and brake lights by the game's rule, the night `headlight_b` beam on the road) |
| Sky gradient (dome) and the fog's front/back colour | atmosphere sky keys (the sky dome's vertex colours) | done (the dome's scale constant not decoded; irrelevant to the look) |
| Fog | `.atm` FogFar: exponential, 0.5 / FogFar by view depth ([formats/track.md](../formats/track.md)) | done (the front/back colour's heading sign open) |
| Exposure | the race frame times a gain that follows its brightness ([formats/effects.md](../formats/effects.md#exposure-and-glow)) | done, on by default (`engstrom --no-exposure` turns it off; whether the game runs it is open); the glow not ported |
| Sun flare and its reflection | atmosphere `SunFlare`, `SunReflection`, `SunShape` … | flare and the reflection in the cars' env map done |
| Sky clouds | `sky.dlh` cloud meshes: Unlit ABlend, Standard Alpha Blend, Anim Alpha-Add, Standard Alpha Test and Constant Colour (no track uses Cloud Sprite) | done (by those programs' rows) |
| Screen effects | `MotionBlur`, `SceneRadialBlur` (nitro?), `SceneColorMatrix`, `Exposure` (atmosphere `ExposureBias`), `2DBlur`, light blur (`LightBlur`), `Antialias` effects in effects.dat | `MotionBlur` done (speed and nitro, effects.md, "Motion blur"); `SceneRadialBlur` unused; `Exposure` done (above); depth of field (`DOF_BUT`) done ([effects.md](../formats/effects.md#depth-of-field)), its open points there; glow (`GLOW_BUT`, 2DBlur) open |

`.dlh` node types, from the 107 files: 3 lights (the flares), 4 effect
references (`effect_<name>`), 6 markers (crowds, cruise-mode moves,
`tunnel` and `reverb` zones). The track tool's names for 4 and 6 were
guesses and need correcting.

## Order of work

Done: Tarmac (its technique and cloud shadows), the SMOKE particle class
(steam, wheel spray, tyre smoke) and the `effect_` nodes, leaves and litter,
light flares, tree wind sway, crowd animation, the buildings' reflection.
Since: Standard Fade-Out's fade, the shiny programs' reflections, and the
other track programs decoded in the research notes (Anim Alpha-Add, Standard
Alpha Test, Building Opaque, AmbientLit, Specular Opaque, Chrome) and
Sea's two looks.
Left: chimney smoke (its placement), the heat haze, and the other partial
and missing rows above.
