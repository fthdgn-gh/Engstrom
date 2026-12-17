# Car and prop physics (`dynamic_*.txt`)

Every car and every loose prop (barrels, bins, lamp posts, a bonnet, bumpers,
mirrors) has a physics description in `scripts.dat`: `dynamic_<name>.txt`,
73 files. Text, one `Key values...` per line, `;` comments.

**Status:** all 73 files parse with the C++ reader
(`src/assets/car_dynamics.*`, `assetcheck`); every car has four wheels and
four tyre contacts. The vehicle simulation is decoded and ported (`src/physics/`,
tested): see [Simulation](#simulation), including the `.ocd` collision
meshes and [collisions](#collisions) with walls and other cars, and the
[upgrades](#upgrades). **Open:** `Sleep`, sphere colliders (props only), and
the points listed there.

## Structure

A file is one object: `[BeginCar]` … `[EndCar]` (59 cars and car variants),
`[BeginDynamicObject]` … `[EndDynamicObject]` (13 props) or
`[BeginCollisionObject]` … (1). The game skips a line whose key it does
not know. `[EndCar]` closes the car: after it, the first key the game knows
ends the read, and the car keeps what came before (the J1CustomCars mod
puts its gearbox variants there, `[BeginGearbox]` … `[EndGearbox]`, so the
original ignores them). Inside, object values and blocks:

| Key | Meaning |
|---|---|
| `Name`, `Primary`, `MaxCollidees` | Name; the car's main body; how many objects it can touch at once |
| `Mass` | kg |
| `Inertia x y z` | Moment of inertia per axis as a factor of `Mass` (kg·m² = Mass × factor) |
| `CentreOfGravity x y z` | m |
| `FrontWeightDistribution` | Share of the mass on the front axle (0.5) |
| `LocalGravity` | Gravity factor (1.0–1.5): scales gravity, suspension stiffness and tyre forces |
| `DragCoefficient`, `Sleep a b` | Props |
| `TorqueCurveX`, `TorqueCurveY` | Engine rpm and torque factor at each (7–9 points); the first is idle, the last the rev limit |
| `MaxTorque` | N·m at factor 1 |
| `ForwardGearRatios`, `ReverseGearRatio` | 4–6 forward gears (`GearRatios` in 4 files); reverse is used × 0.6 |
| `EngineInertia`, `ClutchSpeed` | kg·m²; `ClutchSpeed` is not read by the simulation |
| `SteeringFactor`, `SteeringSpeed` | Steering response |
| `PowerRangeMin`, `PowerRangeMax` | rpm band; the automatic gearbox uses the maximum |
| `ABS`, `ASR`, `ASRFactor` | Anti-lock brakes, traction control and its strength |
| `TimeFactor` | Multiplies the car's time step |

A key a file does not set keeps the game's default: 1 for `SteeringSpeed`,
`ASRFactor` and `TimeFactor`, 0.5 for `FrontWeightDistribution`, 0 for the
other numbers, empty lists. `ASRFactor` is missing from a few cars
(`dynamic_commodore.txt`, `dynamic_subaru_wrx.txt`, the AI and test files),
`TimeFactor` from the Evos, the Impreza and both WRX files.

Blocks:

| Block | Keys | Meaning |
|---|---|---|
| `[BeginLineCollider]` | `ID`, `Point`, `End` (cm) | A ray from the body down to the ground: one per wheel, the suspension's travel |
| `[BeginMeshCollider]`, `[BeginMeshCollidee]` | `ID`, `File` (`.ocd`), `Mu`, `Restitution` | The body's collision mesh (hitting and being hit) |
| `[BeginSphereCollider]`, `[BeginSphereCollidee]`, `[BeginClippingPlane]` | `Centre`, `Radius`, `Point`, `Normal` | Simple shapes, mostly props |
| `[BeginTyreContact]` | `ContactId` (the line collider), `MaxCompression` (m), `Mu`, `Restitution`, `Stiffness` (N/m), `DampingRatio`, `WeightDistribution`, `LateralStiffness`, `LongitudinalStiffness`, `LateralMu`, `LongitudinalMu`, `MagicFormulaB/C/D/E` | A tyre on the ground: a suspension spring and the tyre model below |
| `[BeginSpringContact]`, `[BeginRigidContact]` | `ContactId`, `ClippingPlane` (point, normal), `MaxCompression`, `Mu`, `Restitution`, `Stiffness`, `DampingRatio` | Body points that touch the ground (bottoming out, roll-overs) |
| `[BeginWheel]` | `WheelId`, `WheelRadius` (m), `FinalDrive`, `WheelInertia`, `Width`, `MaxSteerAngle` (rad), `BrakeMu`, `HandbrakeMu`, `AxleMu`, `Drive` (1 = driven), `BaseHeight` | A wheel |

Wheels and contacts 0, 1 are the front left/right, 2, 3 the rear.

**Values carry over.** The reader keeps one staging record: `[Begin…]`
only sets a flag, `[End…]` copies the staged values into a new contact or
wheel, and nothing resets them. So a block starts from the previous block's
values (contacts share one record across tyre, spring and rigid contacts),
and an empty block repeats the one before: files describe the front-left
tyre and wheel, and only what differs for the others.

Some files close a collider with the other kind's end (`[BeginMeshCollidee]`
… `[EndSphereCollidee]`); the reader closes any open collider.

## Tyre contacts

`[EndTyreContact]` gives each tyre a sprung mass of
`Mass × FrontWeightDistribution × ½` (front, contacts 0 and 1) or
`Mass × (1 − FrontWeightDistribution) × ½` (rear), and a damping
coefficient `2 × DampingRatio × √(k × sprung mass)` with the stiffness
`k = Stiffness × LocalGravity`: the `DampingRatio` is relative to critical
damping.

## Tyre model

A combined-slip Pacejka "Magic Formula", per wheel. From the contact patch's
velocity and the wheel's steering angle, the slip angle α (`atan2`), and the
longitudinal slip:

```
κ = (ω · r) / (v · cos α + ε) − 1          α clamped to ±90°
```

Then, with load `Fz`, `Cy`/`Cx` the lateral/longitudinal stiffness and
`μy`/`μx` the lateral/longitudinal mu:

```
σy = tan α · Cy / (Fz · μy)        σx = κ · Cx / (Fz · μx)        σ = |(σx, σy)|
F  = D · sin(C · atan((1 − E) · B · σ + E · atan(B · σ)))
k  = (Cy · μx) / (Cx · μy)                       precomputed at load
c  = 1 if σ ≥ 2π, else (k + 1)/2 − (1 − k) · cos(σ/2)/2
Fy = F · c · tan α · μy · Fz / |(κ, c · tan α)|
Fx = F · κ · μx · Fz / |(κ, c · tan α)|
```

So at small slip the tyre is linear with cornering stiffness about
`B·C·D·Cy`, the force peaks at about `D · μ · Fz`, and slip in one direction
reduces grip in the other. The contact stores Cy, Cx,
μy, μx, B, C, D, E, E/B, k.

## Simulation

Decoded from the game's car simulation and ported in
`src/physics/vehicle.*` (tests: `tests/vehicle_test.cpp`; `assetcheck`
drops every car onto flat ground and checks it settles).

### A frame

The car steps once per game frame with that frame's time, scaled by
`TimeFactor`. The original caps the game at 60 fps; the port steps at a
fixed 60 Hz, so the handling does not change with the display rate, and
draws the cars between their last two steps by how far the frame is into
the next one (`RaceSession::drawnPlacement`), so their motion stays even at
any frame rate.

1. Nitro burns 2.5 units a second while it fires (the driver fills 15).
2. Brakes: each wheel's brake follows the pedal. With `ABS`, above
   √200 ≈ 14 m/s, a wheel slipping below κ = −0.15 has its brake released;
   otherwise its brake moves towards the pedal at 15 per second (minimum 0.05).
3. Driven wheels spinning (κ > 0.05) get braked by `1 − throttle`; then every
   driven wheel's brake is scaled by `1 − throttle/2`.
4. `ASR` (traction control): when the largest driven slip (driven read by
   the place in the hit list, as for power wheelspin below) exceeds
   `(1 − ASRFactor)·3 + 0.2` (0.29 for the 350Z) the throttle is cut to
   `1 − min(slip, 1)`. Off while steering hard (|steer| ≥ 0.75) below 8.94 m/s.
5. The automatic gearbox runs (below) if no driven wheel slips more than 0.8.
6. Collision (see [Collisions](#collisions)): the line
   colliders are cast and tyre contacts made where they hit; the hull is
   tested against the track's ground and walls and the other cars, making
   rigid and spring contacts; contacts already too deep get impulses.
7. One RK4 step of the whole state (every stage
   evaluates forces with the full step).
8. The deepest track contact still too deep pushes the car out ([Collisions](#collisions), "Projection").
9. The clutch (below).

### State and forces

The state is the centre of gravity's position, an orientation quaternion,
linear and angular **momentum** (Baraff style), the engine speed and each
wheel's spin (rad/s). Inertia is `Mass × Inertia` per axis, a diagonal body
tensor (the 350Z: 1363, 1515, 1212 kg·m²). Momentum is clamped
to ±150 m/s × Mass sideways and −100…+20 m/s × Mass vertically, then the
angular velocity (world axes, from the world inverse inertia) to ±4π rad/s
about x and z and ±1.5π about y, the angular momentum made again from it.
The world inverse inertia used both ways is the one set by the state
evaluated last (the RK4 limits each stage before setting it), so the limit
turns with the orientation of a stage behind: the start for the first
stage, then each stage's predecessor, and the last stage for the result.
It only differs while the car turns fast (`physics::limitSpin`; tested in
`tests/vehicle_test.cpp`).

Forces for one evaluation:

- **Gravity:** `10 × LocalGravity` m/s² (15 for the 350Z).
- **Suspension**: with compression `x` clamped to
  `0…MaxCompression`, `k = Stiffness × LocalGravity` and
  `c = 2 × DampingRatio × √(k × sprung mass)`:
  `Fz = clamp(k·x − c·v_n, 0, MaxCompression·k)` along the ground normal
  (`v_n`: the contact point's velocity along it).
- **Tyre**: the Magic Formula below runs on `Fz / LocalGravity`
  and its force is multiplied by `LocalGravity`. Its weight fades in from 8
  to 10 m/s, out between |α| 0.3 and 1.0 rad, out for κ above 0.7 or below
  −0.6, and with ground tilt (normal's up component below 1, zero at 0.8).
  The rest is sliding friction `μ·Fz` (the tyre's `Mu` times the track surface's μ) against the patch's slip velocity
  (×0.4 when slow or locked, ×0.1 for power wheelspin, linear below 1 m/s).
  "Power wheelspin" is κ > 1 with throttle above 0.5 on a driven wheel, but
  the game takes "driven" from the wheel at the contact's place in the step's
  list of tyre hits, not from the contact's own wheel (a hit keeps its place
  when a deeper one replaces it). With every wheel down in wheel order the two
  agree; with a wheel in the air the later contacts read their neighbour's
  flag (wheels front-left, front-right, rear-left, rear-right on a
  rear-driven car with the front-right airborne: the rear-left tyre is
  second in the list and reads the front-right's "not driven", the
  rear-right reads the rear-left's "driven"). The game's collision pass
  reports the track before other cars, and on the track walks the gathered
  ground triangles one by one, testing every line collider against each:
  so a tyre's place is set by the first gathered triangle its ray crosses
  (colliders in file order within one triangle). The gather is a depth-first
  walk of the `.cld` quadtree (children x<,z< / x>,z< / x<,z> / x>,z>; a
  leaf's triangles in stored order; each triangle once; [track.md](track.md),
  "Collision (.cld)"), so the order follows the track's triangles, not the
  wheels: in the port's recorded races, with all four wheels down, it
  differs from wheel order in a fifth to a half of the steps. The port
  numbers its tyre hits the same way (`Vehicle::orderTyreHits`), tyres on
  other cars after. A ray is reported by a triangle only if its depth (the
  ray's length left past the triangle) plus the surface's ground offset is
  above 0 (on grass a ray that barely reaches the triangle makes no contact
  at all). OPEN: how the game's line-against-triangle test treats a ray
  through an edge is not decoded. The gather box is the square around the bounding sphere (see
  Queries).
  An unsteered wheel spinning backwards gets no longitudinal Magic Formula
  force: the code adds it and takes it away again (kept as coded).
- Tyre forces turn the body with **half** their torque; the suspension with
  all of it.
- **Air drag:** `−v̂ · |v|² · DragCoefficient × slipstream` (plus airfoils,
  below), at the centre of gravity.
  No file sets `DragCoefficient`, so every car has the default **1.55**
  (the game's built-in default): 1.55 N per (m/s)², about 15 kN at
  360 km/h, which caps cars near 200–260 km/h. The slipstream factor
  (worked out once a frame before the physics) is
  `1 − clamp(|v_other|²·7e-5, 0, 0.5)` when the car's centre is within 447 cm
  of the point 600 cm behind another car's (along that car's velocity), else
  1; the first such car in the race's list counts. The game also notes the
  pair and the distance ÷ 447 (their use is not
  decoded). The port works it out every physics step (`game::RaceSession`).

### Wheels and drivetrain

- **Brakes**: wheel torque `−(BrakeMu·brake + HandbrakeMu·handbrake + AxleMu)·sign(ω)`.
  The reader stores any `HandbrakeMu` over 100 and under 10000 as 10000
  (values of 100 or less, and 10000 or more, stay as written). 27 cars'
  files give 3000, 4000 or 8000, so their handbrake is the 10000 one.
- **Tyre reaction:** the tyre force along the wheel times the radius.
- **Engine**: with the clutch idle, locked or in neutral,
  `curve(ω_e) × MaxTorque × throttle × 2.8`, × the turbo factor, × the nitro
  factor while it fires; always minus engine braking
  `ω_e / ω_limit × (1 − throttle) × MaxTorque × 2`. `TorqueCurveX` is stored
  in rad/s (rpm × π/30); the curve interpolates linearly.
- **Clutch slipping:** per driven wheel, with `d = ω_e − |ratio|·FinalDrive·ω`:
  torque `sign(d) × 160 × ratio` (500 in reverse), linear within |d| < 10;
  taken from the engine, given to the wheel.
- **Clutch locked:** driven wheels turn with the engine
  (`ω = ω_e / (FinalDrive·ratio)`); their torques load the engine through the
  gearing, and the engine's inertia becomes
  `EngineInertia + Σ |1/ratio| · WheelInertia / FinalDrive` (not squared, as
  coded).
- A step may not carry a wheel past zero (brakes dominate) or past free
  rolling (the tyre dominates).
- The engine speed stays between the first and last curve points. Nitro
  moves the last point out to ×1.45 its engine speed (the curve's own point,
  so its last stretch is longer and the torque near the old limit higher),
  which also raises the limit. Measured against the original (race 59
  captures, 2026-12-17): with only the limit raised, the car fell up to
  2.5 m/s behind in half a second on nitro past the old limit.

The port: `physics::Engine`, `physics::Clutch` (open, slipping, locked),
`physics::Gearbox` and `physics::Coupling` in `src/physics/powertrain.*`;
the tyre contact's forces in `src/physics/vehicle.cpp`.

### Clutch and gearbox

- Gears are indexed 0 reverse, 1 neutral, 2… first gear on.
  `ReverseGearRatio` is stored × 0.6. A shift re-slips the clutch.
- **Clutch**: engages when the throttle opens and disengages
  below 1.01 × idle rpm off throttle; locks after 0.2 s (first gear or a
  downshift) or 0.4 s (an upshift). `ClutchSpeed` is not read.
- **Gears**: the game's gear change stops at the 6th forward gear; no
  shipped car has more than 6.

J1CustomCars (the original game's car plugin; docs/port/modding.md) adds,
and the port reads, as the plugin documents them:

- `ShiftTime <s>` (0.02..2) in the car: an upshift's take-up; a downshift
  and pulling away half of it. `ShiftTimeVariation <from> <to>` (-1..1):
  a time in that range added to each shift (the total kept in 0.02..2).
  The port draws it from a generator seeded by the car's name, so a replay
  draws the same. Without them the times are the game's.
- `ForwardGearRatios` with 7 or 8 values, all driven (the first 8 of more).
- `[BeginGearbox]` … `[EndGearbox]` blocks **after** `[EndCar]` (the game
  stops reading there): gearbox variants the workshop sells, at most 3.
  Lines: `Name` (quoted; default `Gearbox <n>`), `Price` (default 10000),
  `ForwardGearRatios`, `ReverseGearRatio`, `FinalDrive` (every wheel's),
  `ShiftTime`, `ShiftTimeVariation`; what a block leaves out is the car's
  (a block without `ShiftTime` takes the car's time and variation). The
  gear slider works on a variant's ratios as on the car's.
- **Automatic gearbox**: up above `PowerRangeMax × 1.02`
  (not from first while steering over 0.5 below 12 m/s; then 1.5 s before a
  kick-down); kick-down at throttle > 0.6 below `0.75 × PowerRangeMax`; down
  off throttle below `0.6 × PowerRangeMax` (0.5 s apart). `PowerRangeMin` is
  not read.
- **Which gearbox**: the player's is set every frame from the AUTO-GEARS
  option (GAME page), and is manual in a Sprint whatever it says. With it
  on, the gear buttons do nothing; with it off they shift up and down. An AI
  car's is automatic. Past the finish, when the AI drives the player's car,
  the port makes its gearbox automatic too (whether the game's option still
  holds then is not decoded).

### Driver input

Each pedal counts only past 0.2 (below it, 0): throttle = pedal², brake =
pedal³, the handbrake on past 0.2 (and on while the race's countdown runs).
Steering aims at a target, moves towards it at a limited rate, and the car
gets `clamp(SteeringFactor × sensitivity × that)`. The rate and sensitivity
are the driver's tunable settings, registered by name: "STEERING SPEED"
0.61 per second (three times that when the stick does not pull the way the
turn moves; 3000, at once, with USE STEERING WHEEL), "CAR SPECIFIC
SENSITIVITY" 0.83 and "SPEED DEPENDANT SENSITIVITY" 0.0017 (a tuning value
with the range 0.001–0.003; no reader found). When the turn ends up on the
other side of the target (the stick thrown across), it drops to 0 at once.
The steer angle is `MaxSteerAngle × steering`.

The target is the stick through a **response curve**, `sign × |stick|^e`
(the C runtime's `pow`, held within ±1), with the options screen's
per-player steering SENSITIVITY slider `s` (0..1), and the speed shrink
`(1 − mph/140)·0.75 + 0.25` (a quarter at 140 mph):

| USE STEERING WHEEL | MULTI-TURN WHEEL | USE SPEED DEPENDENT STEERING | Target |
|---|---|---|---|
| off | — | (not read) | curve with `e = (1.1 − 1.1·s) + 0.07`, then the shrink |
| on | on | — | `(s + 1) × stick`, linear, held within ±1 |
| on | off | on | curve with `e = (1.65 − 1.65·s) + 0.8`, then the shrink |
| on | off | off | the same curve alone |

1.0 adds 0.05 (a double) instead of 1.1's 0.07 for the first row. MULTI-TURN
WHEEL is the setup tool's (JuicedConfig) checkbox, the registry's `MultiTurn`,
off unless ticked; the port's `[wheel] multi-turn-wheel` in settings.toml.
Keys give ±1, which the curve leaves alone. The defaults, as the game's
WHEEL OPTIONS screen shows them on a profile never changed: USE STEERING
WHEEL off, USE SPEED DEPENDENT STEERING on, USE FORCE FEEDBACK on, FORCE
FEEDBACK STRENGTH and STEERING SENSITIVITY at 5 of 10 segments (so `s` =
0.5: a pad's `e` = 0.62, half stick steers 65 %). The device layer also
builds an axis table, `(1 − a)·x + a·x³` with a = −0.2 when speed-dependent
steering is on and +0.2 when off; which axis it shapes is not known, so the
port does not apply it.

**Gears from the pedals** (automatic gearbox only): REVERSE past 0.2 takes
reverse at any speed and is the throttle (squared). Otherwise THROTTLE past
0.2 takes neutral when the car stands (|forward speed| below 0.1 m/s) on a
brake over 0.9 (cubed: the pedal past about 0.97), so the engine revs on the
line, or else first gear from reverse or neutral. With manual gears only
GEAR_UP and GEAR_DOWN change gear (down through neutral to reverse); THROTTLE
drives in any gear.

**Nitro** (NITRO held, the race under way): it fires only with a nitro
fitted, the throttle past 0.9 (squared: the pedal past about 0.95), no brake
and a forward gear. In an Extreme Nitrous race the tank is set to 15 every
frame and the same rule fires it without NITRO. **Open:** `SteeringSpeed`'s
use.

### Upgrades

The garage's performance parts change a car's own copy of its dynamics when
the car is made for a race. The port does
the same (`game::applyParts`) before it builds the vehicle.

**Part files** (scripts.dat, read in this order: `gearboxes.txt`,
`suspensions.txt`, `exhausts.txt`, `wheels.txt`, `nitros.txt`,
`turbos.txt`, `brakes.txt`, `tyres.txt`, `ice.txt`, `induction.txt`;
`moddefs.txt` is not read): blocks `[BeginMod] <TYPE>` ... `[EndMod]` with
`LEVEL` (`Street` 0, `Sports` 1, `Prototype` 3, anything else Competition
2; a block without one is Street: `[BeginMod]` resets it, so every rim is),
`SUPPLIER`, `SHAPE`, `COST`, `PHYSICS a b c d` (the parts screen's four
meters only), `DATAVAL v` (what the physics uses), `TEXT` (the part's name in the
shops), `UIONTEX` (its picture in their lists), `UIOFFTEX` (unread). The type word gives the category: SUSPENSION 0, EXHAUST 1,
NITRO 2, TURBO 3, WHEEL 4, BRAKE 5, TYRE 6, ICE 7, INDUCTION 8, GEARBOX 9.
Reader: `assets::addParts`.

**A car's parts** sit in its record: one byte per category,
the part's index in its file, −1 for stock; the gear
slider (0.5), the chip (1.0), the nitro tank and
the horn (the garage's horn part, `carhorn<n>`).

**What they do** (`D` = the part's `DATAVAL`):

| Part | Change |
|---|---|
| Nitro | nitro torque factor = D + 0.2; tank = the record's |
| Turbo | turbo factor = D; without one, a `STOCKTURBO` car (cardefs) gets 1.01 |
| Brakes | every wheel's `BrakeMu` × D |
| Suspension | every tyre contact's `Stiffness` × D (damping follows: 2·ratio·√(k·m)) |
| Exhaust, induction | `MaxTorque` × D each |
| Chip | `MaxTorque` × the chip (0.95..1.05) |
| Tyres | every tyre contact's `LateralMu` × D (the combined-slip constant follows; `LongitudinalMu` unchanged) |
| Gear slider | the forward ratios × (1 + 2·(slider − 0.5)·0.1); not reverse, not the final drive |
| Gearbox, wheels, ICE | nothing in the physics |
| Custom spoiler / front bumper | a downforce airfoil (0.25·\|v\|² at −1.5 m / 0.15·\|v\|² at +1.5 m): below |

No part changes the rev limit or the mass. Damage can blow a turbo (factor
back to 1.0) or make the nitro tank leak ([damage.md](damage.md)).

**Turbo spool**: torque × ((turbo − 1)·spool + 1), with
spool = 0 when turbo is exactly 1, else, with lo/hi = `PowerRangeMin/Max`
and mid = lo + 0.1·(hi − lo): min(rpm/hi, 1), times clamp((rpm − lo)/(mid −
lo), 0, 1) below mid. No lag: it follows the revs. The boost gauge and the
turbo whine use it too (`physics::Vehicle::turboSpool`).

**Which parts** (one randomiser, used for every category):
arcade races give every car, the player's too, parts by its
`modLevel`: 0 stock, 1..3 a random part of that level (Sports, Competition,
Prototype), 4 the best (the first Prototype part, else the last); a random
draw is retried up to 101 times for the level, so in effect any part of that
level is equally likely. Randomised cars get a full tank (15) and the horns
in turn (1..6). The game draws with `rand()`; the port picks once among the
level's parts (any part when there are none), from a generator seeded with
the race number, so a race can be run again (`game::arcadeEntries`). The quick race uses the same randomiser
for its opponents when the player's car has parts (the best parts if it
has a Prototype one, else one random level each; `game::buildCustomRace`,
game-modes.md, "Custom race"); so do the collection files' `Prototype` /
`AutoMod` lines and the `-automod N` switch, which Engstrom does not use.
The arcade race list builds its preview of the player's car with the level
**one below** (`modLevel` 1..3 gives Street, Sports, Competition parts; 4 the
best), which the bhp it shows confirms; the race itself passes `modLevel`
as it is (open: whether that field is already one less, i.e. whether the
car raced is the car previewed).

**Power** (the bhp the menus show): a sweep of the engine speed from the
torque curve's first point to its last in 250 rpm steps; at each, the
curve (linear between points) × the turbo factor × `MaxTorque` (with its
parts) × the speed in rad/s × 2.8 is the power; the highest, × 0.00048103448
− 0.5, truncated, is the bhp. No nitro, no turbo spool. Arcade race 1's FTO
with Competition parts: 376 (peak at 6750 rpm); race 2's Celica SS-I: 291.
`game::carBhp`.

### Wear

Every car in a race wears its tyres and its brakes, 0..1 each (the car
record's tyre and brake wear; a career car keeps them between races,
[career.md](career.md#after-the-race)). Per game frame of `dt` seconds:

- **Brakes**: while the brake control is not 0 (any amount): wear + 0.01 ×
  dt, and every wheel's `BrakeMu` = the brake base / (1 + wear). Not on a
  career test drive. Fully worn brakes brake half as hard.
- **Tyres**: for each wheel on the ground whose (crash + slide + spin) ×
  0.4 (1.0 in Show Off) is above 0.05 (the tyre smoke's amount: the wheel
  effects' smoothed slide and spin, 0..1 each, and the car's crash value,
  50 after a damaging hit while it grinds on; [damage.md](damage.md)): wear +
  0.0004 × dt, and every tyre's `LateralMu` = (1 − 0.1 × wear) × the tyre
  base, its combined-slip k worked out again. At most 0.0016 a second (four
  wheels); fully worn tyres grip 10 % less sideways. `LongitudinalMu` is
  untouched.

The bases are taken as the car is built: the **tyre base** is the last
tyre contact's `LateralMu` *before* the parts, the **brake base** the last
wheel's `BrakeMu` *after* them (the brake part's factor kept). The game
writes the grip and the brakes only from the first frame that wears them,
not from the stored wear when the car is built. So from the first slide
every tyre has the same grip, the last contact's, and the tyre part's grip
bonus is gone for the rest of the race; from the first touch of the brake
every wheel brakes as the last wheel (front brakes usually drop to the
rear's value). Both follow from the game's code; the brake base is also seen
in the game's own saves (a CR-X: 2000, its rear wheels' `BrakeMu`, the
fronts being 5000; an Eclipse with a brake part of 1.15: 2300). That the
contacts and wheels are taken in their file order (so "last" is the rear)
is shown for the wheels by those saves; for the tyre contacts it is assumed
alike (**Open**; no shipped car with front and rear `LateralMu` apart, such
as the 350Z's 2.5 / 2.7, has been checked).

Which wear a race starts from: in a career race the player's crew's cars
race on their own records (their wear goes on, and what the race leaves is
kept); the rival crews' cars and every car in other races start unworn. A
restart, and the start of a replay, leave the crew's cars' tyres and brakes
unworn (the game repairs them; a restart also puts the nitro tank back to
its value at the start). The next heat of a sprint starts as a restart does,
so each heat from unworn tyres and brakes. The port's replay runs the race
again from its recorded controls, so it starts from the wear the race
started from (else it would not drive the same race); only what is kept on
the record is unworn. Nothing stops the wear at the finish: cars still
braking or sliding after it wear on until the race is left.

The port runs it on its 1/60 s steps after each car's physics
(`game::CarWear`). It does not wear the brakes during the countdown: every
car is on its handbrake there, the player's too (the game's control code
sets it while the count is not 0). **Open:** whether the game wears the
brakes of a player pressing BRAKE on the grid. **Open:** whether
the game stops it for a car whose wheel effects are turned off, and during
a replay's fast-forward; whether watching a replay wears the crew's cars
again (the port keeps them unworn after one).

### Airfoils

An airfoil is a force growing with the speed squared at a point of the
car, with extra drag: in the body step its `Force` × |v|² is applied at its
`Position` less the centre of gravity, both in the car's own frame (the
step sums its forces in the car's frame: gravity is turned into it, an
airfoil's force is not), and its `DragCoefficient` adds to the car's.

- A **custom spoiler** (the look's spoiler slot past the STANDARD part)
  adds one at (0, 0, −1.5) m with Force (0, −0.25, 0), no drag; a **custom
  front bumper** (front bumper slot) one at (0, 0, +1.5) m with Force
  (0, −0.15, 0). So 400 N at 40 m/s from a spoiler, mostly on the rear axle.
  Arcade cars with a mod level get random custom kits, so they have them
  too; career cars by their record. On the dynamometer the list is empty.
- The reader also takes `[BeginAirfoil]` blocks (`Position`, `Force`,
  `DragCoefficient`); no shipped file has one.

`physics::Vehicle` (the airfoils), `game::applyParts` and
`game::markBodyKit` (which cars have a custom kit).

### The race's tuning

Each car in a race drives its own copy of its dynamics, which the race
tunes after the car's body is built. So the inverse mass, the inertia and
the springs (`k` is fixed when the file is read) keep the file's values;
only what is read live changes:

- **The opponents' cars:** `LocalGravity` × 1.2, and `Mass` capped at
  1666 kg. That mass and `LocalGravity` feed gravity
  (`10 × LocalGravity × Mass`), the tyres' scale and the body contacts'
  weight share, so an opponent's car presses down 1.2 times as hard (a car
  over 1666 kg less) against its unchanged inertia: more grip, and a deeper
  sag on its springs.
- **The player's car:** `LocalGravity` + 0.05 for a rear-driven car, − 0.05
  for the four-wheel-drive and turbo class (the class of the opponents'
  cornering table, docs/formats/opponents.md "Car classes"); a front-driven
  car keeps its own.

The port: `game::RaceSession::addCar`, `physics::Vehicle::tuneForRace`.
**Open:** the opponents' path also sets `SteeringSpeed` 2 and the centre of
gravity's z (0.25 for a rear-driven car, else 0.1) after the body is built,
and the player's path sets that z before it, from the front and rear wheels'
places and `FrontWeightDistribution`; which of these reach the physics is
not proven, so the port keeps the file's. Whether the dyno and the
test drive's cut scene tune their cars is open too (the port does not).

### Tilt limit

Once a frame, after the frame's physics steps, every car (the player's and
the AI's, in a race, on the dyno and in the test drive's cut scene) has its
tilt limited. The body's angles are read as the game keeps them, with `R`
the body-to-world rotation and `R = Ry(heading) · Rx(pitch) · Rz(roll)`:

- pitch = −asin(R₁₂), about the car's side axis (positive: nose down);
- heading = atan2(R₀₂, R₂₂);
- roll = atan2(R₁₀, R₁₁), about the car's nose.

**The roll spring.** A torque of −40000 · roll / π N·m about the car's
nose axis (about −12700 N·m a radian) is added for the next step. It acts at
any roll, measured against world up, not the road, so it leans on a car in
every corner and on banked or sloped roads too. The game also computes a
pitch term, −40000 · max(0, (pitch/π)² − 0.3), but it can never act: an
arcsine stays within ±π/2, so (pitch/π)² is at most 0.25.

**The 60° clamp.** When pitch or roll is beyond ±60° (strictly), it is
clamped to ±60°, and the world angular momentum's x part (pitch clamped) or
z part (roll clamped) is zeroed. The heading is never clamped. The car is
then turned to the clamped angles, built in the order Rx · Ry · Rz, which
is not the order they were read in. So when a car is clamped while pitched
and not facing along the world's z axis, pitch and roll mix: a car facing
90° and pitched 70° nose down comes back level in pitch but rolled 60°. This
is the game's own (1.0 and 1.1), kept. A car can never lie on its roof or
stand on its nose.

### Off-road drag

Sand and grass slow the car and jolt it, per wheel on level enough
ground (contact normal's up > 0.5), before the physics step:

- A drag factor moves 0.1 a wheel a frame towards the
  surface's: tarmac 0, sand −20, grass −5, wet sand −10, wet grass −5;
  any wheel on tarmac sets it back to 0.
- The force is the car's velocity in its own frame × the factor × its
  speed (m/s), 0.3 of it for wheels 0 and 1; at 20 m/s on sand, up to
  8000 N a rear wheel. It goes into the external force,
  which the physics adds in the car's frame, so it pulls against the
  motion.
- With a chance of speed/5 × dt a frame, a random push of up to ±250 N on
  all three axes at once.
- Its torque, the wheel's contact point × the force scaled by (−0.002,
  0.0002, −0.002), goes into the external torque. The port uses
  the wheel's point in the car's frame (GUESS: the game's may be
  in the world frame).

The port: `game::OffroadDrag`, `physics::Vehicle::addExternalForce`.
Coasting from 27 m/s for 2 s on flat ground: 19.4 m/s on tarmac, 9.0 m/s on
sand.

### Scraping the track

Once a frame, after the tilt limit: when any of the body's contacts of the
frame's last step is with the track (no other car), and the car moves at
over 20 m/s, its speed is cut by 30 m/s a second (by the frame's time, at
most to a stop), the direction kept. A wall slide or a grounded floor at
speed brakes the car at about 3 g. Every car, the player's too.

### Collision meshes (`.ocd`)

In the car archives: `mesh\<car>_chass_shad.ocd` is the hull a
`[BeginMeshCollider]` names (54–202 triangles), `mesh\<car>_chass_collidee.ocd`
the box of a `[BeginMeshCollidee]` (12–48 triangles) that other cars' hulls
hit. Read by `src/assets/collision_shape.*` (all 150 in the
install parse to the last byte). Little-endian, centimetres, model space:

| Field | Type | Meaning |
|---|---|---|
| point count | uint32 | |
| per point | float ×4 | x, y, z, 1 |
| triangle count | uint32 | |
| per triangle | uint32 ×3, uint32, float ×4 | Point indices; a word the game skips (0; leftovers in the unused `_collider.ocd` files); the outward unit normal (x, y, z, 1) |
| index count | uint32 | Optional: boxes end before it |
| per index | uint32 | Triangle indices, listed by the tree's leaves |
| node count | uint32 | |
| per node | 48 bytes | A bounding-sphere tree, node 0 the root: centre (float ×4), radius, 3 floats (0), int32 next sibling (−1 none), int32 first child (−1 for a leaf), int32 first index (inner nodes: the end of their range), int32 triangle count (inner nodes: 0) |

The reader also records the lowest point's y. Leaves may share triangles; a
query tests each once (a visited bit, `0x80` in the top byte of the first
index, cleared after it).

### Collisions

Each frame the car asks the collision world for every
hit of the car's colliders; each hit becomes a contact for that frame only.
The port: `physics::Vehicle::collide` and `src/physics/body_collision.*`;
`physics::CollisionMesh` stands in for the game's `.cld` quadtree.
Units: collision geometry is in cm in the car's **model** frame; contacts
convert to m.

**Queries** (the track): what lies under the square around the
car's bounding sphere. The sphere is worked out once, in model space:
its centre is the middle of a box grown over the line colliders (each
start, then its end), then the hull's points, then the collidee box's
points, but per axis a value below the minimum only lowers the minimum and
is never tested against the maximum (so a first point holding an axis's
largest value is left out of the maximum; no shipped car's box changes by
it, a mod's can). The radius is the largest
distance from that centre to any of those points. Ground triangles: the line colliders as rays (tyres) and the
hull. Walls: each `.cld` wall segment as two triangles from `low` to `high`
(its surface, cm about the points' height; ±100 m for every shipped wall),
facing the road, hull only. A ground triangle's surface with
`low ≥ −100` lowers its hits by `−low` cm (wheels and body sink into grass
and gravel: −12 and −6 on Speedway). The game also applies the last ground
triangle's offset to wall hits (it never resets it, an apparent slip); the
port does not.

**Hull against a triangle**: skipped when the triangle lies
entirely below the hull's lowest point; else the hull's sphere tree is walked
(into children whose sphere touches the triangle)
and each hull triangle that cuts the triangle (a Möller
interval test: both must straddle each other's plane) gives one hit:

- **normal:** the track triangle's (or wall's, or box face's);
- **depth:** how far the hull triangle's deepest corner is behind that plane,
  so a hull triangle entirely behind it gives **no** hit;
- **point:** on the line where the two planes meet, at the middle of the
  track triangle's stretch of it, clamped to the hull triangle's stretch,
  so always on both triangles.

**Other cars**: if the bounding spheres meet, this car's hull
is tested against the faces of the other's box that face this car's centre
of gravity (`(v0 − CoG)·n ≤ 0`), with the box's `Mu` and `Restitution`.
The same faces take this car's wheel rays (tyres on another car's roof):
a hit is the wheel's tyre contact as on the ground, with the box's `Mu`
for the surface's, the car under it as the ground (the tyre works on the
speed between them); a wheel keeps the deeper of its track and car hits.
The tyre's force acts on this car only; the other car gets a two-body
normal impulse (no friction or spin part) when the tyre is past its
MaxCompression and the tyre's Restitution × the box's is ≥ 0, with the
contacts' slow-separation rule. Ported (`physics::Vehicle::tyresOnCar`).

**Contacts from hits**: the first
contact block with the hull's ID whose `ClippingPlane` the hit point is in
front of. Every car puts the plane at 30 cm (35 on one): hull hits above it
make `[BeginRigidContact]` contacts (sides, roof, walls), below it
`[BeginSpringContact]` ones (the underbody bottoming out). Up to 35 of each
per car (150 of each in all, not modelled). `μ` = block `Mu` × surface `μ`,
restitution = block × surface; compression = depth. Contacts come in the
game's query order: the ground triangles as its quadtree walk meets them
([track.md](track.md), "Collision (.cld)"), then the walls, then other cars;
the order decides which contact a knock dents from ([damage.md](damage.md))
and which are dropped past 35. The port walks the quadtree for the
triangles and keeps its own order for the walls.

**Forces** (every RK stage, full torque): the compression follows the point
as it moves along the normal, the point velocity includes the
other car's.

- Spring: as the suspension, `k = Stiffness × LocalGravity`,
  damped against `Mass × WeightDistribution`.
- Rigid: `Fz = clamp((1.1·x/MaxCompression − 0.01·v_n)·w, 0, 1.1·w)`.
  The weight share `w` is `LocalGravity × Mass × 10 / (rigid contacts) × n.y`
  for contacts with the track facing up, else 0: rigid contacts carry the car
  on its roof but push nothing sideways; walls and cars act through impulses.
- Friction (both): `−(Fz·μ + (1 − |n.y|)·compression·μ·1000)`
  against the sliding velocity, linear below 1 m/s; the second term drags on
  steep faces.

**Impulses** (before integrating): first contacts with cars,
then with the track; only those deeper than `MaxCompression` with
restitution ≥ 0 (never the springs, Restitution −1). A rigid contact adds
its friction again as an impulse (`F·dt`) and an angular impulse
`n·clamp(−ω·n, −1, 1)·dt` that damps spinning about the normal. A car
contact separating slowly (`0 < v_n < 1`) is pushed apart instead at
`max(MaxCompression − compression, −0.3)` with restitution 1. Then, if approaching:

```
e_eff = restitution × clamp((|v_n| − 2) / 3, 0, 1)      no bounce below 2 m/s
J     = −(1 + e_eff)·v_n / (1/m + n·((I⁻¹(r×n))×r))     (+ the other car's terms)
P    += n·J + Jf
L    += r × ((n·J + Jf) × 0.1) + Jω                     × 0.05 above 6 m/s
```

The other car gets the opposite (`−n·J − Jf`, `−Jω`, its own arm). Above
J = 10000 both are also pushed up by 0.15·J, above 30000 by 4500: hard hits
throw both cars in the air. Car hulls and boxes have restitution 0, so walls
and cars stop the car dead along the normal; turning is a tenth of the hit's
torque, so cars glance off rather than spin.

**Projection** (after integrating): the deepest track contact
beyond its `MaxCompression` (restitution ≥ 0) moves the car out by half the
excess. The port measures it in the integrated state; the game uses the
compression of the last RK stage.

### Open

- How the game measures a tyre's compression: the port takes
  how far `End` is below the ground the ray hit, which matches `len − t`.
- Wheel rays against other cars and walls; sphere colliders and clipping
  planes (props); the global contact pools (150 rigid, 150 spring); the
  world clipping planes (`.cld`, source unclear).
