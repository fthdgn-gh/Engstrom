# Opponents (the game's AI drivers)

How the game drives the other cars. They use the same physics and controls
as the player: each frame an AI decides throttle, brake, steering, handbrake
and reverse, and the race puts them on the car. The
port: `game::AiDriver` and its parts in `src/game/ai/` (line geometry,
driving rules, traffic, temperament, recovery).

Units: centimetres for positions and track
distances, m/s for speeds (the physics), radians, seconds. The AI object is
the car's progress object (see
[game-modes.md](game-modes.md#race-progress)).

**Status:** everything below is ported except the pieces each section
lists.

## One frame

The race first puts the AI's **previous** decision on the car
(throttle², brake³, steering clamped to ±1, handbrake, reverse gear while
its reverse timer runs), then updates each car's AI, in this order:

1. the timers ([Recovery](#recovery)), unless paused;
2. the cars around it ([Line choice](#line-choice-and-the-cars-around));
3. which racing line to drive (the same section);
4. the race progress ([game-modes.md](game-modes.md#race-progress));
5. [steering](#steering);
6. [speed](#speed): throttle and brake;
7. [skill and the rubber band](#skill-and-the-rubber-band);
8. [mistakes](#mistakes), last, overriding the rest.

So an AI's controls reach its car a frame late.

## The racing line as a curve

The AI drives on a Catmull-Rom curve through its line's points (a position and a
direction on it): the step from point `i` to `i + 1` at
`t` uses points `i − 1` … `i + 2`; x and z on the curve, y straight between
the two points; the direction is horizontal and unit length. The car's own
place on it is the step before the point it is heading for, at the
fraction of the way there that the progress code measures.

## Steering

1. **Look-ahead** `L = clamp(v^1.8, 50, 1750)` cm with `v` the forward speed
   (50 when not moving forward): 10 m/s → 63 cm, 30 m/s → 456 cm, 50 m/s →
   1145 cm.
2. **Aim**: walk `L` along the line from the car's place (the walk
   measures the first step with the length of the step before it, a quirk
   kept by the port) and take the curve's direction there. The AI turns its
   heading onto that direction (not towards a point): `a = acos(h·d)`,
   signed by the side (`h` the car's horizontal heading).
3. **Back to the line**, only while not sliding (sideways speed under a
   quarter of the forward speed):
   - the cross-track error `e` (cm) from the curve at the car's place;
   - **the pull**: an AI car faster than 10 m/s, within 12 m of its line and
     roughly facing along it (`|a| < 1`) is **moved bodily** towards the
     line by up to `clamp(0.025·v, 0, 1) × 80 cm/s`, ramped in over a second
     (the car's position is set directly). This holds the AI on
     its lines;
   - the correction `c = −e_n²·sign(e_n)·π/4` with `e_n = clamp(e/1200)`,
     less `de²·sign(e_n)·π/4` while the error shrinks (`de = clamp((e_prev −
     e)/70)` a frame); `a += clamp(0.1·race time, 0, 1) ·
     clamp(2B, 0.1, 1) · c`: faded in over the first 10 s, and weak on
     straights (`B`, the bend measure below, from the frame before).
4. **Shape**: `s = 0.5(a + a|a|)`, clamped to ±1, times the car's
   `SteeringFactor`, then clamped to **±0.45**.

**Traffic in steering** (with the line correction, not while sliding): a
car alongside (within 2.5 m sideways and 3 m ahead or behind) that is ahead
on the lap: `a ∓= 0.25` away from it; the swerve below adds `side × time
left` (once per car around, as the game's loop does); in a Sprint, a car
more than 6 m ahead and under 2.5 s from contact is steered round
(`k = (1 − ttc/2)·π/8`, more the more it is in line, within 5 m sideways).

While **reversing** (below): the time left counts down, ends when `|s| <
0.2`, and while it lasts the steering is full opposite lock.

Not ported yet in steering: an oversteer correction from per-wheel values
(which ones is not decoded).

## Speed

1. **The bend measure** `B`: the distance the car covers in
   `T = 3 − skill` seconds, `D = |v|·T`; along the line from the car's
   place in up to ten sub-steps a step (`clamp((D/10)/step, 0.1, 1)` of
   each step; at most ten steps, not past a point-to-point finish), add
   `(1 − (s/D)²)·angle`, with `s` the distance so far and `angle` between
   the curve's direction there and the direction before it (for the first
   sample, where the car is going). So `B` is the line's turning ahead,
   nearer turning counting more: `B = sqrt(min(Σ, 3)/3)`, 0 straight, 1
   sharply bending.
2. **Target speed** `S`: no limit (500 m/s) when `B < 0.2`; else
   `S0 = 109.515·(1 − 1.25(B − 0.2))² + MINCORNERSPEED` (13.41
   m/s, 30 mph, unless the `.spl` sets it; none do), and
   `S = S0·(f + (1 − f)·skill)` with `f = (min(S0, 71.52)/71.52)³`: skill
   only slows the slower corners. After the finish, at most 50 m/s.
3. **Pedals** from `S − v`: more than 1 m/s short, throttle
   `clamp((S − v)/15)` (rolling backwards faster than 1 m/s: brake 1
   instead); more than 1 m/s over, brake `clamp((v − S)/10, 0, 0.95)`; else
   coast. After a point-to-point finish: brake 0.4.
4. **On its side** (exactly two wheels down, and wheels 0 and 2, or 1 and
   3, both off the ground): brake 0.8, throttle 0.
5. **Rear sliding**: when the larger lateral slip fraction of wheels 2 and
   3 is more than 0.02 above that of wheels 0 and 1 (the wheel effects'
   per-wheel value, `|slip velocity across| / contact speed` above 4 m/s,
   [audio-banks.md](audio-banks.md)), the brake is let go. Then traffic.

The skill comes from the next section.

**Traffic** (faster than 2 m/s), for each car around: a slower car ahead
(more than 1.5 m) and in line (within 2.5 m sideways): under 2.5 s from
contact in a bend (`B > 0.3`), brake `1 − ttc/2.5`; within 9 m, brake 1
and, stopped behind it (under 4 mph after the first 1.25 s), a 1.5 s
**swerve** to the side away from its line error (throttle
0.9 while it lasts). A car alongside and ahead on the lap: no throttle, and
brake 1 when touching it (not in a Sprint; the game prints "Backing_off").

**Car classes**: in a bend (`B ≥ 0.2`) the target speed is multiplied by
the car's class, from a table in the game's code by car: ×0.95 for the
rear-driven cars, ×1 for the front-driven, ×1.1 for the Evo 6 and 8, GT-R,
Impreza, WRX, Eclipse and 3000GT (`config/car-classes.toml`; a car not
listed, a mod's, by which wheels drive). Not on a straight, and not the
finished cars' 50 m/s.

**After the finish** on a point-to-point route (a sprint's drag strip
too): throttle 0, brake 0.4; the car counts the metres it drives on, and
past 17 m × (the cars in the race − its finishing place + 1) it brakes 0.5
and its velocity across and along the car falls 3 % a frame, so the
finishers stop in a line, the winner farthest (`game::AiDriver`). On a
circuit a finished car laps on at up to 50 m/s.

The game's throttle ramp (a traction limiter against wheelspin) resets on
a value that the code never fills, so it leaves the throttle alone; not
ported (a live read could still find otherwise). Not ported yet: an
oversteer correction (`2(R − F)²` of the rear's extra slide added to the
steering by the yaw rate's sign; which way it turns is open). There is no
roll-out: the code for one (15 m at throttle 0.4) is set up and then
cleared for every car as the grid is placed, in every race type.

## The grid

Before the go every car, the player's too, is held the same way: after
each physics step its velocity is set to (0, 0.001, 0) m/s in its own
frame (its turning kept), the handbrake is on and the clutch is open; an
AI car sits in first gear with the manual box, and brakes only once it
has crept faster than 0.01 m/s (so the grid shows no brake lights). The
player's pedals count from 10 s before the go (before that the AI's
blips drive its car, as during the track intro); between 10 and 5 s
first gear is put in from neutral or reverse; the handbrake stays on and
nitro and the reset wait for the go. There is no false start. At the go
every car's clutch starts engaging (locked after 0.2 s) and the AI's box
turns automatic, its handbrake off a frame after the player's. Each AI
car also blips its engine: each driver draws an "on" blip of
0.5-0.95 throttle lasting 0.1-0.325 s and an "off" of 0-0.36 for
0.1-0.325 s (each from `rand % 10`). When a blip's time is up the next is
off if `(rand % 10)/11` is at most a chance, else the other one. Over the
last 8 s, with `k = (8 − time to go)/8`, the chance is `0.7 − k` and every
frame the on blip gains `k/75` throttle and `k/100` s, so by the go the on
blips are full throttle and long. The throttle goes on the car squared,
as the AI's always does. The game adds its bumps once a frame; the port
once per 1/60 s. Every driver starts on the off blip.
Port: `game::GridRevs`; the cars are pinned and on their handbrakes in
`game::RaceSession` (in neutral rather than first with the clutch open:
the same for the engine; the AI's brake stays on once it crept), the
player's pedals from 10 s before the go (the engine revs
free, as with the game's open clutch).

## Skill and the rubber band

After steering and speed, each frame; it scales this frame's throttle and
sets the skill the next frame's speed uses (`S` and the horizon `T`):

1. **Base**: the driver record of the car's grid slot (skill,
   aggression, 0.014/aggression, 0.05·aggression, a mode and a
   "meter"). Read from the running game:
   the drivers are the crews' leaders in `cmscrews.txt` (`DriverName "name"
   skill aggression`, in hundredths), so arcade driver n is crew n's leader:
   1 T.K. 0.50, 2 Biggi Mombassa 0.55, 3 Sue Yen 0.60, 4 Maria 0.60, 5 Jack
   Walker 0.70 (all five read), 6 Melody 0.75, 7 Poppa Zee 0.80, 8 Carlos
   Carillos 0.90 (from the file). The player's own car gets 1 and nothing
   below: no mode, rubber band or mistakes (the AI drives it on autopilot
   and after its finish). The hard
   difficulty option makes it `0.75·base + 0.25`. With no player in
   the race, generic drivers lose 0.1.
2. **Driver mode** (below; after 5 s raced): mode 0 −0.2 and throttle
   ×0.96 (×0.98 named), mode 1 throttle ×0.99, mode 2 +0.28 (generic) or
   **+0.2 (named: a crew's driver)**; on hard a crew's driver's throttle
   cuts are skipped.
3. **The rubber band**: about every 20 s (a chance of `0.05·dt` a frame) the
   car samples its place and its gap to the player (the player's lap
   distance less its own, m). Placed behind the player: skill `+0.35 ×
   min(gap, 100)/100` (0.5 on hard). Otherwise, with the player `g` m
   behind: from 10 m to 150 m back, `p` rises from 0 to 0.3 (0.1 on hard);
   skill `−p`, throttle `×(1 − 0.2p)`.
   (No player: the player's place counts as 4 and the gap stays 0.)
4. **`AILevel`** (the arcade file's, stored ×0.01): skill
   `+AILevel/100`; when negative also throttle `×(1 + 0.25·AILevel/100)`. So
   −20: skill −0.2, throttle ×0.95.
5. Skill and throttle clamped to 0..1.

The port draws the samples from a seeded generator per car, so a race
replays the same.

## Line choice and the cars around

**The cars around**, each frame, one record per
other car: its position in this car's frame (x right, z ahead), the gap in
lap distance (theirs less mine, by the nearer way round; on a
point-to-point route a car before the start or past the finish counts as
at 0), the time to contact `|d|²/(Δv·d)` (d between the cars in m, Δv my
velocity less theirs; 100000 when not closing), sorted: cars up to 10 m
behind first, then those ahead, nearest first, then the rest.

**The line**: `FAST` or `ATTACK`, never `CENTRE`. The player's
car and every car in the first 4 s take whichever is nearer (the player's
line only matters to its race progress, which tests its planes on the line
driven). After that, with the first car around 10 m behind to 20 m ahead
and ahead on the lap: the other line from it (unless the 3 s lock is on);
else `FAST`, lock off. A change is only made with that car at least 8 m
away; it starts the 3 s lock and restarts the pull towards the line.

## Driver modes

Each driver is attacking (mode 2), steady (1) or easing off (0), with a
**meter** 0..2. A crew's driver starts attacking, a generic one steady,
the meter at 0. A crew's driver decides 1-5 s into the race (random), then
every 0.2 s (at once again after a change), from the nearest cars on the
lap ahead (A) and behind (B), in m (1000 for none):

- **alone** (none ahead, nobody within 100 m behind): easing off;
- **a fight** (a car within 50 m, either side; with both within 90 m, or
  the one ahead within 50 m and nobody within 90 m behind; and always in
  a Sprint): attacking while the meter is below 1.75; steady once it has
  been above 1.99, and above 1.9 for more than 5 s;
- **otherwise**: attacking below a meter of 0.5, steady to 1.5, easing
  off above.

The meter, each frame: attacking it rises `f × 1.4 / aggression` a second
(aggression as the crew file gives it, 35..90); steady it falls
`0.0005 × aggression`, easing off three times that. The pressure `f`:
`2 − 0.04 × the gap ahead` (m) within 25 m, else 1 / the car's place; 2.5
for a car ahead of the player at over 20 m/s with someone within 15 m
behind; × 0.3 for a crew's driver behind the player. (The game reads the
gap behind as unsigned, so a car behind only counts within a metre.) It
stays 0 after the finish. So in a fight the meter fills and mistakes come
quicker; a leader alone eases off; a driver far from anyone settles
around a meter of 0.5, between attacking and steady.

A teammate (a car of the same crew) within 10 m behind forces 10 s of
easing off (mode 0): a crew's driver at its decision, instead of deciding;
anyone else (the player's crew mates keep the mode they have, steady from
the start) only when already easing off. A crew mate whose spin its speech
spoke of eases off the same way (audio-banks.md, "Race speech"). A crew
order (career.md, "The crew panel") moves a crew mate's mode up or down by
one (0..2), ends any easing off, and is decided on at once. Arcade drivers
have no teammates. Port: `game::DriverMode`.

## Mistakes

Last in the frame, overriding the rest; not for the player's car. About
once per *n* seconds of steering, *n* from the driver's mode and meter:
attacking `(2 − meter)·20 + 0.5` (40.5 s at 0), steady
`(2 − meter)·100 + 12`, easing off 200; with the meter above 1.9 (not
easing off) 0.5. A generic driver's are ten times rarer. When
steering more than 0.1 at over 10 m/s and a random draw allows
(`rand·interval < dt`), a **wobble** (0.3 s: steering 0.2 against the turn,
handbrake 0.7, throttle 0.7, brake 0.5) or, one time in eleven, a **spin**
(1.2 s: full lock into the turn, handbrake 1, brake 0; over when slower
than 5 m/s), then 5 s without. A named driver (the arcade's are) makes them
ten times more rarely while the player is ahead, and five times more
rarely on hard (both together: fifty). A generic driver worn out
(attacking with its meter above 1.9 for more than 5 s) is forced: its
interval is 0 and the mistake is always a spin, so it spins at the first
steer at speed.

### Panic

The meter (Driver modes) is the "panic": a driver attacking with a car
within 15 m behind fills it fastest, and at 1.9 its mistakes come about
every half second of steering. When a mistake begins:

- a named driver with the meter over 1.9 eases off: mode 0, the meter
  0.5 down, and no mode decision for 5 s;
- after a spin the decision comes at once instead, and a generic
  driver's meter empties.

**The mark.** While a car's meter is 1.9 or more (every car but the
player's, crew mates included), a "!" in the HUD's font `goodtime11` (at
the screen's font width) floats over it:

- **Place:** its baseline 120 cm above the car's body position, projected
  onto the screen and centred across that point.
- **Colour:** red 230 and blue 0. Green is (2 − meter)·236 (orange-red at
  1.9 and up), and 236 (yellow) on every other 60 Hz step: it flashes.
- **Alpha:** 1 − depth/10000 cm, so it is gone beyond 100 m and behind
  the camera.
- **When not drawn:** in replays, and the port also leaves it out in the
  intro and with the HUD hidden.

Its first mistake takes the meter below 1.9, so the mark shows briefly,
then again once the meter fills back. `play::drawPanicMarks`.

### Name tags

For 2 s after a crew order (DRIVER_TACTICS_UP, _RIGHT, _DOWN, _LEFT; the
game's own controls also have DRIVER_TACTICS3_UP and _DOWN, while watching)
or a watched race's car switch, name tags take the marks' place over every
car but the player's own (crew mates included). The 2 s count down only
while the race runs (not in the pause); a race starts with the tags up
(the timer at 0) until its first frame. Not in replays.

- **Place:** 135 cm above the car, projected; every line centred across
  that point in `goodtime11`, each line's y from the last one's, truncated:
  1. the crew's name (language line 108 + crew; the player's crew: its own
     name);
  2. 15 lower: the driver's short name;
  3. 30 higher than line 2: "BET" (1929), a space and the stake, when the
     player has a stake on that crew (every car of the crew);
  4. 30 higher again: the side bet's stake alone, over the side-bet
     rival's leader.
- **Colour:** white for the player's crew; otherwise red 230, blue 0, green
  (2 − meter)·236, and 236 (yellow) on every other step while the meter is
  over 1.9.
- **Alpha:** 1 − depth/15000 cm.

**Open:** which game types skip the tags (the game's types 3 and 4); the
units of the +15/−30 (the port takes pixels, y down); whether a held key
re-arms the timer (the port: yes, while held); an arcade driver's short
name (the port uses the crew file's driver name). `play::drawNameTags`.
The port keeps the steps in proportion to the text drawn (the game's where
its 800 font files are; `scene::UiScreen::textStep`), as the fixed steps
overlapped with the larger files.

**The difficulty** (A.I. DIFFICULTY, GAME page: NORMAL or HARD) is read
live each frame, so a change in the pause's OPTIONS takes at once. Hard
changes the base skill, the rubber band and the mistakes as above; it
also drops the driver modes' throttle cuts for crew drivers and speeds up
a throttle ramp that is not ported. A replay keeps it per step.

## Recovery

Part of the race progress's timers, each frame.

- **Reversing**: the game's collision handling averages the car's
  contact points; in front of the centre is a front hit. The contacts are
  read on every other frame (the body contacts', [damage.md](damage.md),
  "Knocks"): each such frame with a front hit adds twice its time, one
  without starts the count again, and past 0.6 (about 0.6 s against
  something) the car spends **2.7 s in reverse**: reverse gear, throttle
  0.75, full opposite lock. A knock from behind (50 cm/s or more), kept
  until the next contact frame, ends it after 0.3 s, counted every frame.
  Read in the running game: nose into a wall, 3–7 contact points averaging
  1.4–1.5 m forward and 0.2–0.4 m up set the flag and started the timer. The
  port averages its rigid contacts' arms (whether the game's list also holds
  the underbody's spring contacts is not checked).
- **Reset to the line**: every 10 s, a car that gained less than 10 m of
  race distance in them, or one 10 m under its line, is put back on the
  line (not past a point-to-point finish), if no car was in
  the last 5 s (a cooldown shared by the race). The port's reset is its own
  (onto the line ahead, where there is ground); the game's places the car
  at its point with the line's heading and settles it with 45 physics
  steps of 0.05 s. The port applies it to AI cars only.
- **Under two wheels down**: any car, the player's included, with fewer
  than two wheels touching for over 4 s (on its side against the tilt
  limit, docs/formats/car-dynamics.md, or beached) is put back on the line
  the same way, every frame's check, in every race. For the player the
  screen fades meanwhile, and for 3 s after a reset the player's car has a
  collision flag cleared (what it turns off, likely collisions with the
  other cars, is open; the port does neither). The port uses its own reset
  above. Not for a networked car the race mutes.

## Horn

The race runs it for every opponent each frame (not in
replays). Two meters feed it: **blocked** (0..10) gains 2 per
second while a slower rival is close ahead in its lane (the full-brake case
of the traffic rules) and while a rival alongside is ahead on the lap (2
more per second when the cars touch, outside sprints); the race's tick
takes 1 per second off it. The **swerve** timer is the one above.
With the horn timer below zero and either meter above zero, the
car sounds its horn and the timer is set to −5; otherwise the timer counts
down and, below −5, is set to a random 0–9 s (`rand() % 10`). So it honks
while held up, and once it lets go it waits 0–9 s before it may again.
Teammates (cars of the same crew) do not fill it in two of the three ways
(the car close ahead, the car alongside); touching does, whoever it is. The
port draws the horn's random numbers apart from the driver's, so honking
never changes a race (`game::Traffic::horn`).

**Tailgated** (for the crew mates' speech, audio-banks.md, "Race speech"):
2 a second while the nearest car behind, of another crew, is within 10 m
of it on the lap, from the grid on; from the start the race's tick takes
1 a second off it first and holds it to 0..10 (so it can start a race
above 2). **Spun**: for one step when a spin is cut short below 5 m/s, and
every step it faces more than 2.1991 rad (126°) off its line; never for
the player's car (`AiDriver::spun`, `tailgated`).

## Nitro

Decided right after the bend measure B, for a car with a nitro part.
A decision is taken when its timer runs out; while firing,
the race holds its nitro button down.

- **The straight test:** B < 0.32, forward speed > 10 m/s (> 5 in a
  Sprint), the last throttle ≥ 0.9, the car hardly turning (|yaw rate| <
  0.1 rad/s) and its wheels not sliding (average slide <
  0.1; [audio-banks.md](audio-banks.md#effect-sounds)).
- **A generic driver:** in driver mode 2 (or a Sprint) and the test passes:
  nitro for 0.5 s; else off, next decision in 1 s (a Sprint: 0.1 + 0.25 ×
  random).
- **A named driver** (the arcade's), mode 2 or a Sprint and the test
  passes: in a Sprint nitro for 0.5 s; else for 2 s when the car ahead
  (the first neighbour) is between 6 m behind and 18 m ahead and more than
  2.5 m to the side while this car drives the ATTACK line, or with a chance
  of 0.75 / laps; else next decision in 7 × random s. The test failing:
  next decision in 5 s (a Sprint: 0.1 + 0.25 × random). While firing it
  rations: off when (laps − laps counted) × 15 / laps is more than the
  nitro left.
- **ExtremeNitro races:** the tank is kept full (15) and the nitro fires
  whenever the throttle is over 0.95.
- Finished: off. Tank empty: off for 10 s.

The port: `game::NitroPolicy`, with the driver's mode from
`game::DriverMode` (a generic driver starts steady, mode 1, so it fires
only once attacking).

## Not ported yet

From the map in the decoding notes.

