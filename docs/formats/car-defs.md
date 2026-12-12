# Car definitions (`cardefs.txt`)

Every car's stock parts, the parts it can be fitted with, and the paint
palette. Text, in `scripts.dat`. The header calls it the "Redline Car
Definition File" (Redline appears to be the game's working title).

Reader: `src/assets/car/car_defs.cpp`. **Status:** car entries and the paint
palette are parsed and used by the viewer (stock parts, wheels, exhaust,
paint), and the `[DialColour]`, `[NeonColour]`, `[decalColour]` and
`[WheelColour]` palettes are read and used (HUD colours, neon, decals,
rims), as are `STOCKTURBO` and `MAXDROPHEIGHT`. **Open:** `STATE`.

`scripts.dat` holds many more data tables as text, for later: `wheels.txt`
(aftermarket wheels), `tyres.txt`, `brakes.txt`, `exhausts.txt`,
`gearboxes.txt`, `induction.txt`, `nitros.txt`, `suspensions.txt`,
`turbos.txt`, `moddefs.txt`, `dynamic_<car>.txt` (per-car handling, by the
name), career and crew files (`cms*.txt`, `arcade*.txt`), and localised text
(`jettext?.txt`, `english.txt` ...).

## Syntax

Comments start with `;`. A car:

```
[BeginCar] 350Z "350Z"

MANUFACTURER Nissan Japan
VALUE 36340
STATE NEW

STANDARD FBUMP   "350Z_FBUMP"
STANDARD RBUMP   "350Z_RBUMP"
STANDARD BONNET  "350Z_BONNET"
STANDARD SPOILER "350Z_SPOILER"
STANDARD SKIRT   "350Z_SSKIRT"
STANDARDWHEELS   "WHEEL_350Z"
STANDARDEXHAUST  "EXHAUST_S16"

CUSTOM FBUMP   350Z_FBUMP_VS1 WINGS
CUSTOM SPOILER 350Z_SPOILER_VS4 NUUK
CUSTOM DECAL   350Z_DECAL_TRIBAL_VS1
ALLOW_NONE DECAL

ENGINE_SOUND 350z
[EndCar]
```

| Key | Meaning |
|---|---|
| `[BeginCar] <id> "<name>"` | Starts a car; `<id>` matches `cars/<id>.dat` (case-insensitive), `<name>` is shown in menus |
| `MANUFACTURER <make> <country>` | |
| `VALUE <n>` | Price |
| `STATE` | `NEW` everywhere (**Open:** meaning) |
| `STANDARD <slot> "<mesh>"` | The stock part for a slot |
| `STANDARDWHEELS "<mesh>"` | Stock wheel mesh, used at all four wheel nodes |
| `STANDARDEXHAUST "<mesh>"` | Stock exhaust mesh |
| `CUSTOM <slot> <mesh> [brand]` | An optional part and its brand (`WINGS`, `KAMINARI`, `VEILSIDE`, `NUUK`, `AERO`, ...); a slot other than the nine visual slots (the shipped `WMIR_L` / `WMIR_R`) is ignored |
| `ALLOW_NONE <slot>` | The slot may be left empty |
| `ENGINE_SOUND <bank>` | Audio bank under `audio/cars/` |
| `BORROW <car>` | (Engstrom's own, for mods) `cars/<car>.dat` searched after the car's own archive, for meshes and textures it lacks; that car's `_PRIMER` and `_BODY` materials take this car's paint |

The first car is a placeholder, `none`; the other 52 are the game's roster.

Two car archives have no entry:

- `cars/commodore.dat`: a Holden Commodore cut from the final roster (the
  Holden Monaro CV8 is in the game instead), with no `_ui` archive. It has
  its body (every detail level, glass, interior, lights), its collision
  meshes and `dynamic_commodore.txt` (1590 kg, 304 Nm, five gears), but no
  part meshes: no bonnet, bumpers, skirts, spoilers or wheels, no
  reverse-light or sponsor mesh, no `DECAL` node. EX's Holden Commodore mod
  revives it: its entry borrows the Monaro's bonnet, bumpers and wheels
  (`BORROW monaro`; the Monaro is built on the Commodore).
- `cars/xrx8.dat`: a set-aside copy of the RX-8 (the `x` prefix marks
  development leftovers, as in `xxxcontrols_dx9.txt`).

Slots: `FBUMP`, `RBUMP`, `BONNET`, `SPOILER`, `SKIRT`, `DECAL`, `WMIR_L`,
`WMIR_R`.

## Mounting parts on the model

Parts go on the empty nodes of the car's `.boh` model
([boh-model.md](boh-model.md)). Mesh names resolve as
`mesh\<name>.d8m` in the car's archive, then `<name>.d8m` in `carmesh.dat`.

| `.boh` node | Part |
|---|---|
| `FBUMP`, `RBUMP`, `BONNET`, `SPOILER` | `STANDARD` entry of the same slot |
| `SSKIRT_L`, `SSKIRT_R` | the `SKIRT` entry plus `_L` / `_R` (e.g. `350Z_SSKIRT_L`) |
| `EXHAUST_S`, `EXHAUST_O` | `STANDARDEXHAUST`, one tailpipe per node; mirrored left to right on `EXHAUST_O` |
| `WHEEL_FL`, `WHEEL_RL` | `STANDARDWHEELS` as stored |
| `WHEEL_FR`, `WHEEL_RR` | `STANDARDWHEELS` turned 180° about the vertical axis: wheel meshes are modelled for the left side (rim facing −x) |

Some `STANDARD` meshes do not exist (e.g. `350Z_SPOILER`): those cars have
no separate stock part for the slot.

Exhausts are shared parts: `<name>.d8m` in `carmesh.dat` holds one tailpipe
for every `STANDARDEXHAUST`. Some car archives also carry a
`mesh\<name>.d8m` with two tailpipes (charger, 350z, mr2, 300zx, s2000,
nsx); these are stale copies the game does not draw (the MR2's pipes are
104 cm apart, its nodes 97 cm), so exhausts are looked up in the shared
meshes first. The mirror on `EXHAUST_O` is inferred: it keeps the pair
symmetric where the tailpipe sits off its node's centre (RX-8, Camaro Z28,
about 5 cm). The game's part code is not decoded yet.

**Open:** `DECAL`, `HEADLIGHTS`, `REARLIGHTS` and the mirror nodes.

## Paint palette

After the cars, `[BeginColour]` blocks define the 30 paints offered for every
car, each named by the comment above it:

```
;;gold;;
[BeginColour]
BaseColour         156 111 0
MetallicColour     191 177 13 1.00
PearlescentColour  34 4 0 0.16
[EndColour]
```

Colours are 0–255; the fourth value is "shineyness", 0–1 (the file's
spelling). A car's paint goes into its `<id>_BODY` material
([materials.md](materials.md) `Car
Body`): `Car Colour` the base (×0.8 when the material is `Metallic`),
`Metallic Colour`, `Pearlescent Colour`, `Metallic Shininess` = 30 − 25 ×
the metallic shineyness, `Pearlescent Shininess` = 6 × the pearlescent's +
0.01.

### Default colours

`arcadecollection.txt` gives each of the 52 cars a colour of its own,
`BeginCar <id>`, `BaseColour r g b`, `MetallicColour r g b`, `EndCar`
(`PearlescentColour` is allowed but unused). `BaseColour` is the base and
the pearlescent colour too; the shines are 0.5 (metallic) and 0.1
(pearlescent); a car without a line keeps white base, black metallic,
white pearlescent. The game reads it once per run into the custom race's
car records, so custom race's car screen first shows each car in it (the
Punto yellow, 239 189 14).

## Visual parts

How a car is dressed (the port:
`assets::CarLook`, `game::arcadeLooks`, `scene::CarModel`).

- **Slots** FBUMP, RBUMP, BONNET, SPOILER, SKIRT, HEADLIGHTS, REARLIGHTS,
  WMIRROR, DECAL: each car has a list per slot, its `STANDARD` mesh first
  (if it has one that is not `NONE`) and then its `CUSTOM` meshes in file
  order. A car record's slot is an index into it; −1 the stock part, 0x7f
  none. Only the first five and DECAL ever get a mesh: a skirt is two,
  `<mesh>_L` on `SSKIRT_L` and `<mesh>_R` on `SSKIRT_R`; a vinyl is a shell
  `<car>_DECAL_<NAME>` on the `DECAL` node, its material `DECAL_<NAME>`.
- **Part meshes** carry the body paint: their `<id>_PRIMER` material
  becomes `<id>_BODY` (the chassis' primer stays).
- **Rims and exhaust** are the WHEEL and EXHAUST parts' `SHAPE`
  (`wheels.txt`, `exhausts.txt`; else `STANDARDWHEELS`, `STANDARDEXHAUST`):
  every rim is a whole wheel of the same size. A rim colour tints the
  custom rim's materials (`<rim>`, `_BS`, `_B`, `_LOD`).
- **Decal colour** tints a `Coloured Spec ABlend` vinyl (those materials
  have no `Z-Bias`; the port gives a vinyl the 0.4 the `Standard Alpha
  Blend` decals carry, so the shell never loses its depth test to the
  body from a grazing angle); **window tint** is
  the `<id>_GLASS` material's base opacity toward black; **ride height**
  drops the `_CHASS` node (and every part on it, not the wheels) by
  `MAXDROPHEIGHT` (default 6 cm) × the height; **neon**: the ground glow in
  its colour.
- **Arcade races**: a car with a mod
  level gets a random kit from each slot's list (never the stock entry),
  a vinyl (any but PROTO and the crews'; the prototype level PROTO),
  neon in a `[NeonColour]`, a `[decalColour]`, tint 0.5 and ride height 0.8
  (prototype 0.8, 1.0), and its fitted rims and exhaust. Opponents are
  painted from the palette (entry `((raceA + i) × 5 + raceB) % 30`, raceA
  and raceB the race's place in the file by fives, i the opponent:
  GUESS); the player has the race's livery (`CarColour`, `CarDecal` n and
  colour, `CarWheel` rim and colour, `CarNeon`; a colour of 1 1 x means
  none) and the bonnet `((raceA + 1) × (raceB + 1)) % bonnets`.

### Sponsor stickers

A car model's `<car>_SPONS` mesh carries nine sticker materials,
`decal_spons_1..9`. With the car record's stickers on (the default; the
workshop's sponsor decals turn them off and on), sticker k shows the maker
of the performance part fitted in category k − 1 (suspension .. induction,
not the gearbox) as the texture `decal_<maker>`, tinted by the stickers'
colour (white by default; a Coloured Spec ABlend material); a category
with no part, or stickers off, shows the blank `alpha2`. Where each sits on
the car is the mesh's own. Race cars' stickers follow their fitted parts.

The port draws from its own random
generator, not the game's `rand()` sequence, so the kits differ from the
game's in a given race.

## HUD colours

`[DialColour] r g b  r g b` lines (11 in 1.1) are the HUD colours the
garage offers for a car: the first triple colours the race HUD's panels,
rev counter and map frame, the second its digital readouts. The game reads
each line as a pair of colours. Parsed into
`CarDefs::dialColours`; see [ui-windows.md](ui-windows.md).

| # | Panel | Text |
|---|---|---|
| 0 | 53 206 220 | 0 0 0 |
| 1 | 82 227 127 | 0 0 0 |
| 2 | 250 167 12 | 0 0 0 (the HUD files' own colours) |
| 3 | 186 96 11 | 255 239 130 |
| 4 | 115 82 182 | 0 0 0 |
| 5 | 38 39 194 | 182 182 253 |
| 6 | 255 255 255 | 0 0 0 |
| 7 | 33 108 23 | 186 252 177 |
| 8 | 236 232 45 | 0 0 0 |
| 9 | 91 120 89 | 5 232 0 |
| 10 | 41 42 37 | 252 159 12 |

A car's own colours live in its record; a new record (every car of an
arcade race) has entry 5, the blue (read from the running game on the
player's car of an arcade Show Off; the record keeps the panel colour at
alpha 200, but the HUD draws it opaque). The garage's choice replaces them
on a saved car (a career race's HUD takes the car's own). The panels coloured: the rev counter's and
speedo's backgrounds, the map glow, and the digital readouts' boxes (time,
best, record, world, and Show Off's score, move points, combo and bonus
move); the text colour goes to the speed, gear, times and Show Off's
readouts (score, move points, combo, the bonus move, top scores).

`[NeonColour]`, `[decalColour]` and `[WheelColour]` lines follow the same
pattern for the other garage colour options: one `r g b` colour a line,
read by `parseNeonColours` and `parseColourList` for the neon, decals and
rims.

## Car value

What a car is worth, as the game reckons it for a Show Off's car
multiplier (its value × 0.00005, kept within 1 to 3; [game-modes.md](game-modes.md),
"Show Off"): the cardefs `VALUE`, plus

- each visual slot (the nine body slots and neon) holding a custom part:
  (its index in the slot's list + 3) × 500. The stock part (index 0, the
  `STANDARD` mesh), an unset slot and "none" add nothing; fitted neon is
  index 1, so 2000;
- each performance part fitted: its `COST` (an index past the category's
  list counts its first part); none fitted adds nothing.

The sum, never below 199, rounded to a whole number. A worn car's
multiplier is lowered by its body damage (a career car's,
`ShowOff::carMultiplier`; arcade cars are new).
Arcade races dress their cars as above; a custom race offers a stock or a
modified car, and in the career the player buys and fits the parts, the
HUD colour and the window tint, so the same record gives their value.
Checked against the running game's records (the slots and parts it holds).
The port: `game::carValue`.
