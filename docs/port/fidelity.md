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
   gear and the clutch (`physics::Vehicle::setDriveState`).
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
weather dry              (or wet)
controls held            (or blended: between samples as the game's replay blends its keys)
s <time> <centre x y z> <orientation x y z w> <velocity x y z> <turning x y z>
  <wheel spin 0-3> <rpm> <gear> <clutch> <throttle> <brake> <handbrake> <steering> <nitro>
```

One `s` line per sample, on one line in the file. Units: metres, m/s and
rad/s in the car's frame (x right, y up, z ahead), the gear as the game
numbers it (0 reverse, 1 neutral, 2 first), the clutch 0 open to 1 locked,
the controls after the game's shaping. A `-` in place of the six velocities
has them made from the samples either side (`game::fillVelocities`); a `-`
clutch is taken as locked in gear and open in neutral. A sample's controls
are the ones driven from it to the next.

Traces captured from the original game are not in this repository.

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
arcade race once, then its controls and gears drive the car alone (the
autopilot also pulls its car towards its line, outside the physics). Its
windows must come out at zero, which shows the check itself is sound. On
race 1 for 60 s, with exact velocities, the median is 0 and the 90th
percentile 2 cm. With velocities made from the samples, the median is
0.1 cm. What is left is state a trace does not carry: the off-road jolts'
random draws and the tilt limit's roll spring. `tests/vehicle_test.cpp`
checks the same on a flat plane without game files.

`--self` also gives the trace made as coarse as the attract demo's keys
(below). Its errors are what that coarseness alone costs.

### The attract demo: a shakedown only

The attract demos (`attracts\attract1-2`, [formats/replays.md](../formats/replays.md))
are the only recording of the original game's cars on hand. They make poor
references:

- They hold a key every 0.25 s, the throttle in thirds, the steering in
  fifteenths and the brake as a bit; there are no velocities.
- Their cars are opponents, which the AI drives and pulls towards its line.
- Which build's physics recorded them is open: `attract3` and the
  `demoattract` files are from older builds.

attract1 (2,418 windows, six Eclipses) against the attract-quality trace of
Engstrom's own drive, medians:

| Kind | attract1 | Engstrom at attract quality |
|---|---|---|
| straight | 78 cm, 6.6°, 16 °/s | 45 cm, 2.4°, 6 °/s |
| cornering | 62 cm, 6.8°, 16 °/s | 29 cm, 3.1°, 9 °/s |
| braking | 101 cm, 5.4°, 13 °/s | 76 cm, 3.7°, 9 °/s |

Roughly twice the floor: a hint at most, not a measurement.

## Open

- **Captures from the original.** A per-frame trace of the game's own car
  (its state, its shaped controls and the frame's time), driven solo at a
  steady 60 frames a second. Manoeuvres: full throttle from a standstill
  through the gears, braking from speed, a coast down, a steady circle, a
  slalom.
- **Pass and fail.** Thresholds per kind once real captures show what the
  numbers look like; until then the report only describes.
- **Manoeuvre figures.** 0-100 km/h, each gear's top speed, the braking
  distance, the coast-down and the steady circle's speed, compared as single
  figures beside the windows.
- **The frame time.** The game takes one physics step a frame, of the
  frame's smoothed length, while that is at most 0.05 s, two above, three
  above 0.1 s; a per-frame trace (`controls held`) is stepped so, a sample
  gap at a time. A capture's sample times must therefore be the game's own
  step lengths, not the wall clock's. Engstrom races step 1/60 s, so the
  captures that compare like with like are made at a steady 60 frames a
  second.
