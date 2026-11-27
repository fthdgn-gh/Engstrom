# Force feedback and rumble

What the player feels through a force-feedback wheel, and what the port
gives a pad. The game drives DirectInput effects on up to two game
controllers (the first two with force feedback, wheel or pad, one per
player; auto-centring off). Levels below are the game's 0..10000; the port
divides by 10000.

## When

Every frame, for the human player's own car only, when all hold:
USE STEERING WHEEL on (one flag for everyone; the hidden VIBRATION row is
the same flag), that player's USE FORCE FEEDBACK on, the race not paused,
the start timer under 10 s, and the car still driven by the player (not
yet finished). The pause, the finish, the results and the menus instead
stop everything and leave a resting spring (coefficient and saturation
5000), whatever the options say (**Open:** that it really stays with
force feedback off). The overall gain stays 100 %.

## The shared terms

- `v`: the body's speed, m/s.
- `F = ((2 − spin₁ − slide₁) + (2 − spin₀ − slide₀)) / 4`: the front
  tyres' grip, from each front wheel's spin and slide (0..1, as the tyre
  sounds read them; [audio-banks.md](audio-banks.md)).
- `G = 2·clamp(0.1·(½(h₀+h₁) + 10 − ½(h₂+h₃)) − 0.25, 0.5, 1.2) − 0.5`
  (0.5..1.9): the nose's dip, from the wheels' drawn suspension heights `h`
  (cm; they follow the wheels at most 150 cm/s).
- `S`: FORCE FEEDBACK STRENGTH, 0..1 (0.5 by default).
- `K = clamp(F·(S + 0.5)·G, 0, 100)`: 1 on a level, gripping car with the
  defaults.

Values are truncated to whole numbers as the game converts them.

## The effects

| Effect | Kind | Level |
|---|---|---|
| Centring | spring | coefficient 937.5·v, saturation 125·K·v (no limit in the game: past 10000 above about 10.7 m/s, **Open:** what the driver makes of it; the port keeps it to full scale) |
| Body roll | constant | `±min(trunc(|D|/12·255), 200)·50·K`, D = (h₀ − h₁)·(suspension DATAVAL + 1)/2 (0 stock); the sign by D (**Open:** which way + turns the wheel) |
| Damping | damper | coefficient `clamp(3.5·(20 − v), 0, 70)·50·K`, gone from 20 m/s; saturation 10000 |
| Crash, from the front | square, 150 ms, period 75 ms, fading out over the last 20 ms | 255 × the crash value |
| Crash, from the back | the same | 180 × the crash value |
| Crash, from a side | constant, 150 ms | ±255 × the crash value, by the side hit |
| The road | triangle | off tarmac (either front wheel) from 1 m/s: 3000·K, period `min(clamp(200 − 9v, 20, 200), 150)` ms |
| Nitro | triangle, in the road's place | while it fires: `(nitro DATAVAL·140 − 110)·20·K`, period 30 ms |

The crash value is the last damaging knock's ([damage.md](damage.md)):
50 after any knock that dents, falling 5 a second while contacts of 50 or
more go on without a new one, cleared by a step with no contact or a
lighter knock; the side is the hit
point's (from the centre of gravity, the car's frame: within 0.95 of
straight ahead, the front; of straight back, the back). The jolts are sent
again every frame while it lasts (in the game they add up within 150 ms;
**Open:** how the driver takes the sum; the port does not add them).

With both front wheels off the ground (or on too steep a contact) every
effect but the jolts stops, and starts again as a wheel touches. Nothing
answers gear changes or the steering itself; kerbs reach the wheel through
the suspension heights and the road's rumble.

## A pad's motors

The game also works out two rumble values each step for the human's car,
each the highest of its rules, and then drops them on PC (the Xbox
version's design). The port drives a pad's two motors with them on the
game's 1/60 s step (the most of each since the frame before): A the heavy
motor, B the light one (the port's choice). The rules, in order (v the
forward speed, m/s):

| Rule | Motor |
|---|---|
| the four wheels' slide above 0.3 | B ≥ it |
| their spin above 0.3 | B ≥ it |
| their sideways slip above 0.05 | B ≥ it + 0.2 |
| a body contact of impulse 50 or more this step | B ≥ clamp(0.025·v, 0, 1) |
| the crash value (above) | A ≥ it |
| more wheels on the ground than the step before (a landing, a kerb) | A full |
| nitro firing | both full; in an Extreme Nitrous race 0.2 |
| a gear up this step or the one before, v above 2, the AUTO-GEARS option off (the option, not the race's gearbox) | A full |
| the steering damaged, v above 10 | a 3 s cycle: its second half A ≥ clamp(0.04·(v − 10), 0, 0.7) |
| a wheel on sand or grass | B ≥ its jolt chance (speed / 5 × the step); a jolt that step: A full |

The rules about contacts, crashes, landings, gears, damage and the road
are the pad's only (with USE STEERING WHEEL they are skipped). **Open:**
which value the Xbox gives which motor, and whether wet tarmac counts as
a surface for the jolts.

## The port

`game::WheelFeedback` (the effects, from `game::FeedbackCar`:
`RaceDriver::feedbackCar`) and `game::PadRumbleRules` (the motors, stepped
by `RaceSession`); the race sends them
through `platform::ForceFeedback` (SDL haptic: spring, damper, constant,
square and triangle in slots updated in place) and `Window::rumble`, each
frame drawn. With USE STEERING WHEEL off a pad gets the motors instead;
on autopilot neither.
