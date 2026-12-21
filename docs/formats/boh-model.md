# Model hierarchies (`.boh`)

A `.boh` file arranges meshes into a model: a tree of named nodes, each with
a transform, referring to meshes, marking attachment points, or placing light
flares. 428 files: `models.dat` (props, shadows, UI maps), `carmodels.dat`,
and `models\<car>_stock.boh` in every `cars/<car>.dat`.

Reader: `tools/boh.py` (`tree` prints the hierarchy). **Status:** all
428 files parse to the last byte. **Open:** the game's loader has not been
located yet.

```sh
python -I tools/boh.py tree GAME/cars/350z.dat models/350z_stock.boh
```

## Coordinates

Units are centimetres (the 350Z's wheelbase comes out at 264), x to the
right, y up, z forward (the front bumper is at z = +202).

## Layout

Nodes are stored depth-first. Each node is followed directly by its
children.

| Offset | Type | Name | Meaning |
|---|---|---|---|
| 0 | char[32] | `name` | Node name, NUL-terminated (bytes after the NUL are leftover memory) |
| 32 | float[16] | `matrix` | 4×4 transform relative to the parent; the translation is in elements 3, 7 and 11 |
| 96 | uint32 | `type` | 0 = mesh node, 2 = light flare |
| 100 | | | Type-specific data (below) |
| … | uint32 | `childCount` | Number of child nodes that follow |

Type 0, **mesh node**: `char mesh[32]`, the mesh to draw (a `.d8m`, e.g.
`mesh\350z_chass.d8m` in the car's archive), or `NONE` for an empty node.
Compare `NONE` case-insensitively: the RX-8's wheel nodes and the Golf's
`DECAL` node say `none`, and the RX-8 gets no wheels otherwise.

Type 2, **light flare**: `uint32 length`, then `length` bytes of
`KEY=value` lines (CRLF):

```
LIGHTFLARE=car_flare_brk
LIGHTFLARE_SIZE=1000
LIGHTFLARE_BRIGHTNESS=1.0
LIGHTFLARE_FALLOFF_MIN=0
LIGHTFLARE_FALLOFF_MAX=60
LIGHTFLARE_OFFSET=10
LIGHTFLARE_YREFLECTION =car_flare_brk
LIGHTFLARE_YREFLECT_SIZE_X = 200
LIGHTFLARE_YREFLECT_SIZE_Y = 400
LIGHTFLARE_YREFLECT_ALPHA_TOP = 255
LIGHTFLARE_YREFLECT_ALPHA_BOTTOM = 255
```

Spaces around `=` vary; trim keys and values. The `YREFLECT` keys are absent
in 6 of 432 flares. What the keys do: [effects.md, "Light flares"](effects.md#light-flares).

## Cars

Every car's `models\<car>_stock.boh` has the same shape. For the 350Z:

```
350Z_ROOT: mesh 350Z_ROOT
  350Z_CHASS: mesh 350Z_CHASS
    BONNET: attachment point  at (0.0, 94.0, 67.0)
    DRIVER: attachment point  at (-40.3, 96.7, -46.2)
    350Z_RBRKLIGHTON_L: light car_flare_brk  at (-59.8, 81.9, -203.5)
    350Z_REVLIGHT: mesh 350Z_REVLIGHT  at (-49.2, 59.4, -212.2)
    ...
    350Z_HLIGHTON_R: light car_flare01  at (64.7, 69.8, 186.9)
    DECAL, FBUMP, HEADLIGHTS, REARLIGHTS, RBUMP, SSKIRT_L, SSKIRT_R,
    WMIR_L, WMIR_R, EXHAUST_S, EXHAUST_O, SPOILER: attachment points
    350Z_SPONS: mesh 350Z_SPONS
    350Z_BRKLIGHT: mesh 350Z_BRKLIGHT
  WHEEL_FL, WHEEL_FR, WHEEL_RL, WHEEL_RR: attachment points
```

The empty (`NONE`) nodes are where the game mounts the parts the player can
change: bumpers, side skirts, spoiler, bonnet, exhausts, mirrors, lights,
decals, wheels, plus the driver. The part meshes themselves are separate
`.d8m` files in the car's archive (e.g. `mesh\350z_spoiler_vs2.d8m`).
Which part goes where, the stock parts and the parts on offer are listed in
`cardefs.txt`; see [car-defs.md](car-defs.md) for the mapping from nodes to
parts, including the wheels (one mesh, turned around for the right side).

Attachment points across the 54 cars (`_ui` archives excluded):

| Node | Cars |
|---|---|
| `FBUMP`, `RBUMP`, `SSKIRT_L`, `SPOILER`, `DRIVER` | 54 |
| `SSKIRT_R`, `BONNET`, `EXHAUST_S` | 53 |
| `WHEEL_FL`, `WHEEL_FR`, `WHEEL_RL`, `WHEEL_RR` | 52 |
| `DECAL` | 51 |
| `WMIR_L`, `WMIR_R` | 22 |
| `HEADLIGHTS` | 21 |
| `REARLIGHTS` | 20 |
| `EXHAUST_O` (second exhaust) | 18 |

## Lights

Every stock car has three lit-light meshes over its unlit lights and four
flare nodes (all 54 cars; some name them with a model prefix, e.g.
`ZO6_HLIGHTON_L`):

| Light | Mesh node | Flare nodes (texture) | Beam (node −Y) |
|---|---|---|---|
| Brake | `<car>_BRKLIGHT` | `<car>_RBRKLIGHTON_L`, `_R` (`car_flare_brk`) | backwards (−Z) |
| Reverse | `<car>_REVLIGHT` | none | |
| Headlights | `<car>_LIGHTSON` (head- and tail-lights) | `<car>_HLIGHTON_L`, `_R` (`car_flare01`) | forwards (+Z), turned 5° down |

When a car is set up for a race, the game finds them by name, hides the
meshes and switches the flares off. `car_flare01` nodes are turned −5°
about their own X axis when loaded, which tilts the beam
5° down. Switching:

- **Headlights**: set once at load, on at night or in the wet. At night the racer also lays a `headlight_b` ground
  decal in front of the car ([effects.md, "Car shadow and neon"](effects.md#car-shadow-and-neon)).
- **Brake and reverse** (each frame):
  the brake lights while the brake input (pedal³) is not
  0, the reversing light in reverse gear. A flag on the car
  for each stops the switching (what sets it is open).

Port: `scene::CarModel::setLights` and `flareNodes()`; the viewer applies
the rule and draws the flares with the track's (`scene::LightFlares`).
The lamp meshes lie 0.25 to 0.5 cm off the panel under them, with no
`Z-Bias`, while the panel's material may have one (`GOLF_MISC` 0.4,
`350Z_MISC` 0.9). The port applies `Z-Bias`, so from about 5 m those panels
covered their lamps; it now gives the lamps the car's largest.
