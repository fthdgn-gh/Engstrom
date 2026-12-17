# The fidelity check

How Engstrom's handling is measured against the original game's, as numbers
rather than as how a drive feels.

## Why short windows

A whole drive replayed open-loop says little about the handling: the game
splits each frame into one to three physics steps by its frame time, runs
its floats in other modes, and reseeds its random numbers from timing, so
two runs part within seconds however good the port is. Instead the check
works in short windows:

1. Engstrom's car is put in the trace's state at one sample: the body's
   place, orientation and velocities, the wheels' and the engine's spin, the
   gear and the clutch, and the brake and tyre grip the wear has written
   (`physics::Vehicle::setDriveState`).
2. It is driven with the trace's controls, as the game holds them after its
   own input shaping, for half a second (`--window`), stepped as the race
   steps a car: the off-road drag, the step, the tilt limit, the scrape. A
   per-frame trace takes the game's steps (one a frame, see Open); keys
   further apart are split into steps of 1/60 s.
3. Where it ends up is compared with the trace there; the next window starts
   a quarter of a second on (`--stride`).

Each window is filed by what the car was doing, the first that applies:
**contact** (the body touched the track), **air** (fewer than two wheels
down), **braking**, **cornering** (steering past 0.2 or turning past
0.15 rad/s), **slow** (under 2 m/s), **straight**. Per kind the report
gives the median and the 90th percentile of each error's size: position
(cm), heading (degrees), speed along the nose and across it (m/s), yaw rate
(degrees/s) and rpm.

The gears are the trace's (the automatic is off), so a shift the port makes
at another moment does not spoil the windows after it. Before each window
the car drives the gap from the sample before, so the contacts the first
step reads are its own there.

## Drive traces

A trace is one car's drive, sample by sample (`game::DriveTrace`,
`src/game/race/drive_trace.h`). The file is text:

```
engstrom-drive-trace 1
source <free text>
route Downtown_R1
car 350Z
driver player            (or opponent: the race's tuning of the car)
parts <slots...> <gear slider> <chip> <nitro tank> <tyre wear> <brake wear> <horn> <gearbox> <spoiler> <bumper>
weather dry              (or wet)
controls held            (or blended: between samples as the game's replay blends its keys)
race 59                  (optional: the arcade race driven; dresses the car as that race does)
s <time> <centre x y z> <orientation x y z w> <velocity x y z> <turning x y z>
  <wheel spin 0-3> <rpm> <gear> <clutch> <throttle> <brake> <handbrake> <steering> <nitro>
  <brake mu> <tyre lateral mu>
```

One `s` line per sample, on one line in the file. Units: metres, m/s and
rad/s in the car's frame (x right, y up, z ahead), the gear as the game
numbers it (0 reverse, 1 neutral, 2 first), the clutch 0 open to 1 locked,
the controls after the game's shaping. A `-` in place of the six velocities
has them made from the samples either side (`game::fillVelocities`); a `-`
clutch is taken as locked in gear and open in neutral. The `parts` line
dresses the car as it raced (`game::FittedParts`; without it, stock). The
last two are the grip the race's wear writes to every wheel and every tyre
(the first brake write sets every wheel's BrakeMu to one value, the rear
wheels'; a `-` keeps the car file's own per wheel).

A sample's controls and gear are the ones the step from it to the next
used. A capture that reads the game at frame boundaries sees, beside the
state at the start of frame k, the controls of the step just taken (k-1):
it must pair the state of frame k with the controls and gear read at frame
k+1.

Traces captured from the original game are not in this repository.

## Captures from the original

They are made by a separate, read-only tool kept outside this repository: it
reads the running game's memory each frame and writes nothing into it. What
it must deliver, whatever its workings:

- One sample a frame: the state after the frame's physics step, with the
  controls the game will use for the next step. The game writes the player's
  controls after its physics, so a read late in the frame sees them before
  traction control can touch the throttle.
- Times from the game's own step lengths, not the wall clock or the race
  clock (which runs on the raw frame time, not the physics step).
- A new trace wherever a frame was missed, the physics paused, or a frame
  took more than one step.
- The wear's grip as the car has it, when every wheel and tyre share one
  value.

Arcade races at mod level 4 ("the best") give the same parts every time
(only the wheels are drawn at random, and they change looks alone), so a
`race` line is enough to dress the car: race 59, the 350Z on EAST_ANGEL_r2,
is a solo timed lap in the dry. Lower mod levels draw parts at random, which
the capture cannot know.

## Running it

```
replaycheck <juiced-folder> --trace <file.trace>... [--window 0.5] [--stride 0.25] [--csv <file>]
replaycheck <juiced-folder> --attract <1|2> [--save <folder>]
replaycheck <juiced-folder> --self <race> <seconds>
```

`--csv` writes every window's errors, `--save` the traces made from the
attract demo.

### The check's own check

`--self` makes a trace of Engstrom's own drive: the autopilot drives an
arcade race, its pull towards its line turned off (it moves the car outside
the physics), sampled every step from the go. The other cars are left out
of the windows, so a race the player drives alone suits it (race 14). Its
windows must come out at zero, which shows the check itself is sound. On
race 14 for 90 s (358 windows, 10 of them touching the track), with exact
velocities the median is 0.01 cm and the 90th percentile 0.03 cm; braking
alone has a tail (9 cm at the 90th percentile), from state a trace does not
carry, such as ABS's per-wheel brake level. With velocities made from the
samples the median is 0.1 cm. `--save` and `--trace` read back give the
same figures. `tests/vehicle_test.cpp` checks the same on a flat plane
without game files.

`--self` also gives the trace made as coarse as the attract demo's keys
(below). Its errors are what that coarseness alone costs. A trace whose
windows mostly touch the track is reported: there is little clean driving
in it to judge.

### The attract demo: a shakedown only

The attract demos (`attracts\attract1-2`, [formats/replays.md](../formats/replays.md))
are the only recording of the original game's cars on hand. They make poor
references:

- They hold a key every 0.25 s, the throttle in thirds, the steering in
  fifteenths and the brake as a bit; there are no velocities.
- Their cars are opponents, which the AI drives and pulls towards its line.
- Which build's physics recorded them is open: `attract3` and the
  `demoattract` files are from older builds.

Medians of position, heading, sideways speed and yaw rate, against the
attract-quality trace of race 14 (the floor):

| Kind | attract1 (six Eclipses) | attract2 (four cars) | floor |
|---|---|---|---|
| straight | 78 cm, 6.6°, 1.9 m/s, 16 °/s | 55 cm, 3.4°, 0.9 m/s, 10 °/s | 47 cm, 4.1°, 1.1 m/s, 11 °/s |
| cornering | 62 cm, 6.8°, 1.9 m/s, 16 °/s | 54 cm, 7.3°, 3.9 m/s, 20 °/s | 42 cm, 3.9°, 1.1 m/s, 12 °/s |
| braking | 101 cm, 5.4°, 1.3 m/s, 13 °/s | 66 cm, 4.2°, 1.9 m/s, 16 °/s | 75 cm, 3.3°, 1.2 m/s, 10 °/s |

Up to about twice the floor, most in attract2's sideways speed in corners:
inconclusive, with the AI's pull and the recording's build unknown. Real
captures are the measurement.

## The first captures (2026-12-17)

Two drives of race 59 (the 350Z, mod level 4, East Angel), each the whole
race from the grid to its time-out: one driven normally, one with slides
and the handbrake. The captures themselves stay private; the figures:

| Drive | Windows | Position cm | Heading ° | Yaw °/s |
|---|---|---|---|---|
| normal | 257 | 3.1 / 9.0 | 0.27 / 1.52 | 0.92 / 4.68 |
| slides | 261 | 3.0 / 11.4 | 0.25 / 2.70 | 0.76 / 7.65 |

(Median / 90th percentile, against the check's own floor of 0.01 cm.)
What they showed:
- **Nitro past the curve's end** was the largest error (up to 60 cm in a
  window): nitro moves the torque curve's last point, not only the limit
  ([car-dynamics.md](../formats/car-dynamics.md)). Fixed; the normal
  drive's 90th percentile went from 16.2 cm to 9.0.
- **Traction control and ABS** act on the same frames as the game's
  (race59-2: ASR 562 steps against 528, ABS 376 against 369), and the
  recorded throttle is the pedal's (pre-ASR) value. So the windows where
  they act are not wrong for the aids themselves: they are the windows of
  high wheel slip.
- **The tail left** is in slides (heading 2.7-3.2°, yaw 8-11 °/s at the
  90th percentile) and in windows with a gear change (position about twice
  the median). Windows with no aid, no gear change, no nitro and no
  handbrake: 1.7-3.0 cm median, heading 1.1-1.5° at the 90th percentile.

## Open

- **More captures.** A steady corner and a coast-down held long enough for
  single figures; another car (front-drive, four-wheel drive).
- **The slide tail.** The tyres at high slip and the handbrake; the gear
  change's windows.
- **Pass and fail.** Thresholds per kind once real captures show what the
  numbers look like; until then the report only describes.
- **Manoeuvre figures.** 0-100 km/h, each gear's top speed, the braking
  distance, the coast-down and the steady circle's speed, compared as single
  figures beside the windows.
- **The frame time.** The game takes one physics step a frame while the
  frame's (smoothed) time is at most 0.05 s, two above, three above 0.1 s;
  how long each of two or three steps is, is open here; a per-frame trace (`controls held`) is stepped so, a sample
  gap at a time. A capture's sample times must therefore be the game's own
  step lengths, not the wall clock's. Engstrom races step 1/60 s, so the
  captures that compare like with like are made at a steady 60 frames a
  second.
