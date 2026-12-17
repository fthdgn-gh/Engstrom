# Car damage

How knocks dent a car and what fails (Patch #1). The port: `game::CarDamage`
(the knocks and the failures) on a `game::DentGrid` (the cells), and
`game::loadDamageShape`; `tests/damage_test.cpp` pins the behaviour.

## Knocks

The game works out each knock per car on every other frame (the race's
first, third, ...: its body contacts run only then, a setting the game
never changes; seen in the running game, 2026-12-17), from the same impulse
as the crash sounds (audio-banks.md, "Effect sounds"). The velocity a knock
is measured from is kept every frame, so a knock sees its own frame's
change alone, and the frame between is never looked at. The crash's jolt
(force feedback) still falls 5 a second on every frame; the scrape's level
falls only on the contact frames (2.5 a second in all).

- Only the car's rigid body contacts take part (the hull above the
  clipping plane, [car-dynamics.md](car-dynamics.md) "Contacts from hits"):
  bottoming out on spring contacts knocks nothing. A step without a pressed
  rigid contact is no knock.
- `I` = 2 × the change of velocity (cm/s), at most 100 000; ×4 when the
  step's last rigid contact is against another body (a car), whatever the
  others touch; ×3 upside down.
- Above 400, after 0.25 s of racing and before the car finishes, the amount
  is `(I − 400) × 0.003 + 1 + max(n.z, 0)` (n: the other surface's normal in
  the body frame, z forward), ×1.5 for an AI car.
- It is dealt as hits of at most 50, the remainder first, each at a random
  rigid contact's point (from the centre of gravity) scattered ±25 cm. The car hit
  takes the same hits, mirrored (−q, −n).
- A crash in a PerfectLap race ends it (`game::RaceSession`).

## The deformer

A 16 × 16 grid of cells binned by angle round the car's origin (cut to
whole cells: a Poor car's saved cells sit where truncation puts them, not
rounding):

```
i = trunc((atan2(x, z) + pi) * 8/pi)     # 22.5-degree yaw wedges: 0..7 the left side back to front, 8..15 the right front to back
j = trunc((atan2(x, y) + pi) * 16/pi)    # 11.25-degree roll wedges; on the right (i >= 8) j -= 16
i < 0 -> 0;  i >= 8 -> min(i, 15);  j clamped to 0..15
```

At load, every vertex (all LOD groups, plus its node's translation, no
rotation) of the chassis, the stock front and rear bumpers, the bonnet, the
skirts and the sponsor decal makes or joins its cell; each cell counts the
bumpers' and bonnet's vertices in it, and each such part its total N. A
cell's neighbours are the existing cells among the 8 round it (i wraps).

A hit bins its point; with no cell there it does nothing. Otherwise the
neighbours take 0.4 × the amount, then the cell itself, each capped at 20
in all; every part the cell covers gains **the cell's new total** ×
(its vertices in the cell / N). A part's damage is that sum × 0.05,
uncapped. So a run of medium knocks on one corner crushes a bumper (about
20 knocks of I = 2000), while one huge knock saturates its cells at about a
third.

## What fails

Checked for every car, every frame; each failure happens once,
latched until a repair. F, R, B: the front bumper's, rear bumper's and
bonnet's damage.

| When | What |
|---|---|
| F > 0.8 | headlights broken (meshes, flares and the beam on the road off) |
| R > 0.5 | brake lights broken |
| R > 0.5 (0.1 for some car types) | reversing light broken |
| F > 0.99 and a nitro tank not empty | **nitrous leak**: the tank × 0.995 a frame, the local player's only; "NITROUS LEAK" (763) |
| F > 0.99, B > 0.99, R > 0.5, a turbo fitted | **turbo blown**: no boost; "TURBO DAMAGED" (762) |
| F > 0.99, R > 0.99, B > 0.99 (if the model has a bonnet) | **steering damaged**: a random side; the player's steering pulled 0.05 that way (an opponent's steering is written after the pull, so it drives straight); that front wheel drawn steered 0.5 out, turning at 5 %; "STEERING DAMAGED" (761) |
| F > 0.5, then F > 0.99 | the neon is damaged: off one game frame in four at random (it flickers); then destroyed: off, its slot emptied. In the career the slot stays empty until a full repair puts the neon back, but each race starts with the damage flag clear, so a car raced again before the repair loses it for good |

Each message is a 2 s MSG1 message with the race UI bank's `warning`
(`audio/ui/race/race`). There is no leak sound or smoke.

## Dents

What a cell takes moves the body's vertices in it (each mesh vertex plus
its node's translation, no rotation, binned as the hits are). The meshes:
the chassis (`*_chass`), the bumpers, the bonnet and the skirts, by their
vertices' weights; the sponsor decal (`*_spons`) and the vinyl (`DECAL`)
fully. Per vertex, as a cell takes amount `a` (after its cap of 20; a
full cell moves nothing) along the hit's normal `n` (the car's frame):

- weighted: the vertex colour's alpha (the damage byte, for the paint's
  and the glass's scratches; every group of the chassis, glass included)
  takes the bits of `b = min(trunc(cell total × 15), 255)` when it is below
  it (`alpha |= b`: an OR, not a max); the
  weight `w = blue / 255 × a`, and a vertex with no blue stays put;
  unweighted: `w = a`, the alpha left alone;
- the effects' random generator (the 17-word one,
  [effects.md](effects.md)) is seeded with `round((x + y + z) × 0.1)` of
  the vertex as it is now (so a vertex dents the same way each time):
  normal x and y each move by `(U − 0.5) × 0.05`, then the normal is
  renormalised; then x, y and z each move by `U × n × w`.

The neighbours' share (0.4) is applied before the cell's own, and dents
them the same way. Port: `game::CarDamage` logs each cell's take
(`game::Dent`), `scene::CarModel::dent` moves the vertices and uploads the
meshes once a frame; RESTART and RETRY put the meshes back. Not ported:
the caster groups of the projected shadow are not dented. The paint and
the glass show the damage byte as scratches ([effects.md](effects.md#car-glass-material_carglass-read-from-its-shaders)).

## Loose parts

A damaged car's front and rear bumpers, bonnet and side skirts hang loose:
each swings on its mount as the car drives, by how much it has been hit.
Nothing ever comes off. (The game builds a rigid body for each part from
`dynamic_bonnet.txt` and its kin, the bumpers', skirts' and spoiler's,
but never puts it in the physics world; the mirrors' files are never
read. The parts' "detached" flags are never set.)

How loose a part is, `s`, is every hit on it so far × 0.05: like the
part's damage, each cell's hit is shared out by the part's vertices in
that cell, but the whole amount counts, before the cell's cap of 20, and
a full cell's hits too. So a part starts swinging at its first knock.

Each 1/60 s step, per part, with the part's own rules:

| Part | Swing `e` | Axes | Held within |
|---|---|---|---|
| Front bumper | 0.0003 | X, Y, Z | ±0.03 rad |
| Rear bumper | 0.0002 | X, Y, Z | ±0.02 rad |
| Bonnet | 0.0003 | X | ±0.03 rad |
| Side skirts | 0.0003 | X, Z | ±0.03 rad |

```
phase += dt × 4 / (s / 1.2 + 0.0125), wrapped to ±π
w      = −|sin(phase) + sin(0.3 × phase)| / 1.2 × s × dt × e × speed
angles = (w, w, w), plus (Δv.y, Δv.z, Δv.x) × 0.001 × s / 1.2 when the jolt is over 20
each axis the part turns on: clamped to ±100 × e; the others 0
```

`speed` (cm/s), `Δv` (the change of velocity since the step before, world
axes) and the jolt (Δv's size across the ground, x and z) are the part
node's own, measured from its world position step by step (the speed is
the velocity of the step before). The part's node turns by the angles
about its own X, then Y, then Z, about the node's origin (right-handed,
as the spinning track nodes), whatever is fitted there: stock or body kit.
`w` is never positive, so a part swings between its rest and one side;
only a jolt kicks it the other way. The spoiler, exhausts, mirrors and
lights stay put.

In the game the swing is one of the race's track objects, computed on
every other frame with one frame's time (its 60 fps cap: 1/60 s): the
phase moves at half rate, and the speed and `Δv`, measured from the
position since the object last ran, span two frames over one frame's time
(about twice as large: a jolt passes 20 at about half the real one). The
port steps it so, on the race's contact ticks.

Port: `game::CarDamage::looseness`, `game::PartWobble` (stepped with the
race), `scene::CarModel::setLoosePart`; tested in `tests/damage_test.cpp`.
The skirts are parts of the damage for this (their own sums); what fails
still reads the bumpers and the bonnet alone.

## Between races

A career car keeps its damage: the race hits the car's own record, and the
save holds each cell as one byte, `trunc(damage × 12.75)` (old and this
race's together, so a full cell of 20 is 255), read back as byte / 255 ×
20. The failures latched in a race (the steering, the turbo, the nitro
leak, the neon) are kept with the record too. The garage's full repair
clears the cells, the tyre and brake wear, refills the nitro tank and
clears the steering, leak and neon failures, but **not a blown turbo**. The
turbo works again in the next race (its part sets it), but it can never
blow a second time and gives no message. A car with any body damage must
be repaired before it races again ([career.md](career.md), "The cars"),
so a race always starts with clean cells.

When a car with saved damage is set up, the game replays it on the fresh
model. A saved byte b gives the cell `b × (1/255) × 20` of earlier
damage (a cell with some exists even where the model has no vertex).
Then, cell by cell in the grid's order, each damaged cell puts its own
damage aside, takes three random draws for a direction (the second, the
first and the third, each `/32767 − 0.5`, normalised), and is hit with
half its damage: a quarter goes to each cell round it first (each capped
against its own earlier damage and this race's), in the order (yaw − 1),
(yaw + 1), the roll before (same yaw, − 1, + 1), the roll after (same,
− 1, + 1); a race's hits use the same order. Its damage goes back, this
race's part of every cell is set to 0, and every part's looseness
(below) is × 0.2; the parts' damage stays, so the bumpers and the
bonnet start at the replayed value. The failures are the record's saved
flags, not worked out again from the cells.

No car starts a race with saved damage: a career car with any body
damage must be repaired before it can be chosen, a pink slip's car is a
fresh copy, and the rivals' and every non-career car's damage goes with
the race (the rivals never keep damage). A career sprint's heats each
start clean (the restart repairs), so the last heat's damage is what the
car keeps. Where the replay shows is the workshop: a car's menu draws
the car dented at half its damage.

Port: `game::CarDamage::cellDents` gives each cell's damage this race, and
the career adds it to the record after the race (`addRaceDamage`); the
replay is `game::CarDamage::replaySaved`, used by the workshop's car menu
and the dealer's purchase screen (`play::ShowroomView::showDamage`): the
game sets the purchase screen's car up after a Poor car's damage is drawn,
so it shows that damage's dents at half too (the drawn values, not yet
through the save's byte). The save's cells run in the grid's
order (yaw × 16 + roll), as the game's code reads and writes them. Its
random draws are the port's own C runtime sequence (the game's shared
stream cannot be matched draw for draw; it moves only the vertices, not
any amount). A saved Poor car confirms the cells' order and that the
binning truncates. **Open (a live read):** whether the save byte is rounded
to nearest (the game converts in the FPU's current mode, which Direct3D
sets to nearest; the port truncates; the Poor car's cells, 8, 16 and 20,
convert exactly either way); that the purchase
screen's car is the one the damage went to (the code's order shows the
set-up after it); the neon's slot that
the repair puts back. The tyre and brake
wear and the nitro used are kept too ([car-dynamics.md](car-dynamics.md#wear)).

## Not ported

The replay of saved damage in a race (no car starts one damaged, above). The neon's damage and the crash jolts
of force feedback ([force-feedback.md](force-feedback.md)) are ported. A
restart repairs everything in the game (the port does too), but a car
whose turbo had blown restarts with Turbo 1.3, whatever its part gives
(its turbo working, and free to blow again), and keeps 1.3 for later
restarts: only making the car sets its part's value, and a restart resets
the cars it has. (The restart's code hides one call: open.) A replay saved
to a file does not keep a 1.3 start (Engstrom).
