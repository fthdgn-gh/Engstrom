# Cameras

How the game places its cameras during a race. The camera modes live in
code; only the track intros come from files (`<route>_intro.cam`, below).
The port: `game::ChaseCamera` (`src/game/chase_camera.*`),
`game::TrackIntro` and `game::PreStartCamera` (`src/game/track_intro.*`),
`game::CameraLens` (`src/game/camera/camera_lens.h`), used by the viewer.

Units are centimetres and radians.

## Modes

Each frame the race camera does what its mode says.

| Mode | What |
|---|---|
| 0, 1, 2, 7 | Chase camera: near, far, farthest (7 not seen used) |
| 3, 4 | Side cameras on the car (below); no way to them was found on PC |
| 5, 6 | Bumper and in-car views (below; 6 is on the `CHANGE_CAMERA` cycle, 5 is a TV shot) |
| 9 | Track intro: plays `<route>_intro.cam`, then the start timer gets 6 s and the camera mode 10 ([game-modes.md](game-modes.md#race-progress)) |
| 10 | The pre-start sweep across the grid (below) |
| 8, 11–15 | Not decoded (replay, finish and the like) |

**Input** (every frame, from the player's actions):

- `CHANGE_CAMERA` (action 23) cycles mode 0 → 1 → 6 → 0 (from 3 or 4: to
  0); a mode change makes the next update start afresh. A press while the
  start timer is above 4 s sets it to 4 and the cycle still runs.
- `REAR_VIEW` (20) looks back in modes 0, 1, 2, 5 and 6.
- `DRIVER_CAMERA_PAN` (57) pans: the angle eases towards
  −stick × 1 rad at 3 /s and, with the stick centred, also returns to the
  middle at 3 rad/s.

Action indices are into a table of 66 action names; a player's
binding table is read at (index + 1) × 4.

## In-car view (mode 6) and the car-mounted views

The camera is fixed to the car's model (the model origin: the centre of
gravity less its offset), rigid, with no lag; every car the same:

| Mode | Eye (cm, car frame) | Looking back |
|---|---|---|
| 3, 4 | (±105, 70, −10) | (none: rear view is off in these modes) |
| 5 | (0, 40, 130) | (0, 40, −85), turned round |
| 6 | (0, 90, 90) | (0, 90, −85), turned round |

Modes 5 and 6, each frame:

- **Lens**: the chase camera's zoom (1.8 with nitro, at most 1.3 looking
  back), no distance term.
- **Glance**: `DRIVER_CAMERA_PAN` snaps the view a quarter turn each way
  (not eased); not while looking back.
- **Lean**: eases at 3 × dt towards a pitch of 0.005 rad per m/s² of the
  car's acceleration and a roll of 0.1 per rad/s of its roll rate, each
  within −0.08..0.12.
- **Shake**: the chase camera's, with its size scale a constant 0.35 and
  its pace 1.2 (the chase: 0.2 + 0.001 × speed, or 0.5 with nitro, and 2);
  a crash jolt 1.6 times the chase's.
- **Hidden**: the view's own car: its model, ground decal, shadows,
  headlight beam and nitro effects. There is no cockpit or dashboard.
- No wall test, no depth of field; the motion blur runs. Switching in or
  out resets nothing (zoom, lean, shake carry on).

Modes 3 and 4: the lens at scale 1, a shake of 0.005 × speed and pace 1,
no glance or lean, nothing hidden.

The port: `game::RaceViews::standard`'s `in-car` (mode 6), driven by
`game::ChaseCamera`; a mod can add mode 5 and others to the button
([camera-views.md](../port/camera-views.md)). The acceleration is
taken from the forward speed's change over the frame (the game's own
value's frame is open); not ported: modes 3 and 4.

## Chase camera

The camera trails the car at an offset given in the car's frame:

| Mode | One player  | Split screen  |
|---|---|---|
| 0 | 180 up, 530 behind | 170 up, 700 behind |
| 1 | 210 up, 630 behind | 200 up, 830 behind |
| 2 | 270 up, 830 behind | 220 up, 980 behind |

(The test is on the count of local players: one, or two in split screen,
[split-screen.md](split-screen.md); the pitch is −0.10 with two.)
Looking back puts the offset in front (z negated). The distance is also
scaled by `(2 + z)/(3·z)` with the zoom `z` (last frame's, capped
at 1.3 looking back), and in widescreen the camera sits 70 cm
nearer (50 looking back).

### Zoom, shake and blur (nitro)

Ported in `game::ChaseCamera` (the shake in `game::CameraShake`, with its own
random numbers).

- **Zoom**: the target is 1.8 with nitro (the car's nitro state),
  else 1 + 0.0093 × the forward speed (m/s) up to 1.5, over a base of 1
  that a shove of the car's acceleration `a` above 10 raises to
  min(1 + 0.8·a, 1.35) (the port takes `a` along the nose, m/s²; the
  game's value's frame is open); each frame the zoom
  steps (target − zoom) × dt × rate × 60, rate 0.02 with nitro, else 0.01. In
  widescreen the excess over 1 shrinks 2.5% a frame (so the result depends on
  the frame rate; the port takes 60 a second). The field of view is the zoom
  × 1.16235 (looking back at most 1.3): at 1.8 and 0.70 of the distance the car
  looks about half as wide.
- **Shake**: size
  A = (the wheels' largest spin + slide + lateral share (the car's) + 1.4 × nitro + 1.5 × v) × p, with v = speed / 100 and
  p = 0.5 with nitro, else 0.2 + 0.001 × speed; pace T = (nitro ? 0.02 : 0.2)
  × 2 / (0.01 + v). With probability 10·A·dt a frame a big step (amplitude
  0.01–0.02 A, length 6–8 T), else a small one (0.001–0.004 A, 8–10 T/(1 + v)):
  a random tilt (yaw a tenth of pitch) reached along a cosine ease, its length
  scaled by the angle travelled, added to the heading and pitch. With nitro at
  210 km/h a new jolt of 1–2° nearly every frame; without, a slow drift.
  A crash adds a separate jolt: while the car's crash value lasts (50
  after a crash that dents it, running down; 0 once the body touches
  nothing), every game frame a new tilt of between A and 1.25·A of a
  quarter turn, reached in L to 1.25·L (scaled as above), where A =
  min(0.01 × crash, 0.01) × k and L = min(0.04 × crash, 0.1) × k; k is 1
  for the chase camera and 1.6 for the in-car view. Engstrom jolts once a
  1/60 s, as the game's frames.
- **Blur amounts**: the speed's share of 80 m/s (1 with nitro),
  eased 3% a frame (the port: at 60 a second) for the screen's edges; half of
  it at the centre while nitro fires. Drawn by the renderer when the MOBLUR
  option is on (`effects.md`, "Motion blur").

Each frame, with `dt` the frame time and `k` = 1 at 10 m/s or faster,
else `clamp(0.1·speed, 0.5, 1)`:

1. **Target**: the offset turned by the car's rotation, its height kept at
   no less than 70% of the offset's.
2. **Height** eases: `y += 2·k·dt·(target.y − y)`.
3. **Direction**: the horizontal offset turns towards the target's
   (`atan2(x, z)`, minus the pan; plus it looking back) by
   `difference × k·dt·2.4`.
4. **Length** eases towards the target's by `k·dt·2.4` of the difference.
5. **Orientation**: heading `atan2(offset.x, −offset.z)`, which faces the
   car (the game's heading 0 looks along +z and grows towards −x); pitch
   −0.12 (−0.10 in split screen); no roll. The camera does not look at the
   car: it looks over it, so the car sits low in the picture.
6. **Walls**: a line from the car (its
   matrix's translation) to car + 1.1 × offset is tested against the
   `.cld` walls in its box, each as two triangles from `low` to `high`
   (as the physics sees them), counting only walls the car is in front of.
   On the nearest hit `h`, the camera moves to car + (h − car)/1.1 (its
   height: car + offset.y), then rises by `150·f` and pitches by `−0.25·f`,
   with `f = 1 − |h − car|/1.1 / |target|`, how far it was pulled in.
   Without a hit it sits at car + offset. The ground is not tested.

After a mode change (and when looking back starts or ends) the first update
takes the target as it is. The update then applies the shake (with
`0.2 + 0.001·speed`, or 0.5), the crash jolt and the zoom (above).

## Field of view

Cameras give a scale; the game turns it into two
angles and the projection uses them separately
(x scale 1/tan(h/2), y scale 1/tan(v/2)):

- h = scale × 1.16235, × 1.333 with the
  `widescreen` option (registry `widescreen`);
- v = 2·atan(tan(h/2) × height/width), × 1.15 with it.

So scale 1 is 66.6° across at 4:3. With `widescreen` the picture is not
square-pixel: at 16:9, h = 88.8°, v = 66.4°, things 1.19 times wider than
tall. The chase camera's scale is 1.0 at race start (the zoom above
scales it while driving); the intro
shots carry their own (clamped to 0.05..1.5); the pre-start sweep 0.5.
The port: `game::CameraLens`; the viewer assumes `widescreen` on
(`--no-widescreen`: off). The game's REFLECTION option (how often the
cars' reflection cube updates, [track.md](track.md#environment-maps)) is the
viewer's `--reflection 0..3` (default 2).

## Track intro (mode 9)

When a race starts, types 0, 1, 2, 5, 7, 8 and 9 begin in
mode 9 (mode 10 online); a sprint with one of its race settings set (which one is open) skips to mode 10
with 8 s on the start timer; show off and cruise start on the player's
camera. Every route has an intro (scripts.dat, 107 files).

**`.cam` file** (`"%s_intro.cam"` with
the route's world, e.g. `Engstrom_R1_intro.cam`). Little-endian:

| Field | Type | Meaning |
|---|---|---|
| shot count | uint32 | 3 in every file |
| per shot: delay | float | Seconds on the first key before it moves (0 in most) |
| key count | uint32 | 2 in every file |
| per key (56 bytes) | float time, float fov, pad, float x, y, z, float w, x, y, z, pad, float pitch, float heading, uint32 | Seconds to the next key (the last key: how long it holds); FOV scale; position (cm); orientation quaternion, w first; the editor's angles of the view direction (asin(forward.y), atan2(−forward.x, forward.z)), not read by playback |

The pads are `0xcccccccc`. 29 `_rev` intros are byte for byte the forward
route's. Reader: `assets::parseIntroCamera`.

**Playback**: the
start timer is parked at 99 s. A shot holds its first key for `delay`,
travels key to key, each segment taking the key's `time`, and holds the
last key for its `time`. Position: a uniform Catmull-Rom through the keys
with the first and last doubled; rotation: the
game's slerp of the two keys (the shorter way, a lerp for
tiny angles, not normalised); FOV: straight between them. The camera's
frame is the quaternion's matrix, column 2 the view
direction. The cut to the next shot keeps the frame for one update and
starts a one-second cut transition (below). After the last shot the
start timer gets 6 s and the camera mode 10. A missing file does the same
at once. Intros last 14.5–24.3 s.

**Skip:** `CHANGE_CAMERA` while the start timer is above 4 s
sets it to 4 s and the near chase view. The menus' `SELECT` (the `UI`
map: Enter, or a pad's first button) skips it as well (seen in the game;
the port treats it the same).

**Caption** (drawn by the HUD's code, not a window
element): while in mode 9, offline, "Welcome to" (english.txt line 1798)
at x = 60, baseline = the view's bottom − 90 (pixels), and below it, 20 px
lower, `'` + the district + `'`, in concielian12, white. It fades in from
2 to 3 s into the intro and out from 9 to 10 s. The district comes from the
track (by its district, in English in every
language); the port keeps the pairs in `config/districts.toml`. The HUD is
hidden during the intro and shown from mode 10 on.

The port's: the game's fixed 20 px overlap the two lines where its larger
font files draw the text (1600 x 1200; 4K), so the step
is kept in proportion to the text drawn, the game's 20 px where the 800
files are (`scene::UiScreen::textStep`); x and the 90 scale by the text's
multiple from 4K (`textScale`, 1 below 2160 lines).

## Pre-start sweep (mode 10)

On entry: the grid's mean M, half width a and half length b across the
pole's heading h (forward (sin h, 0, cos h)); the ends
P0 = M + (b + 400)·forward + a·(−cos h, 0, sin h) and P1 the same with −a,
each dropped onto the topmost surface (a ray down from y = 1e6) and
raised 65 cm. Each update: position
P0 + (P1 − P0)·s, s += 0.3·dt (across in 3.33 s); looking at the target
(the player's car + 50 cm): r = the horizontal distance,
pitch = atan2(dy + clamp(1 − 2000/r, 0, 1)·120, r), heading = −atan2(dx, dz);
FOV scale 0.5. It ends when s > 1 or the start timer drops below 4 s, which
comes first after an intro (6 s left: the sweep is cut at 60%).

The port (`game::PreStartCamera`) runs the sweep from 6 s down to 4 s and
only then starts the race session with 4 s to the go, since nothing in the
race moves before that; a skip from the intro or the sweep starts it at
once. Recordings keep that hold (`game::Replay::startHold`).

## TV shots (after the finish)

The camera director (started at the
player's finish) holds the near chase view 5 s, then every
3 + 5·rand01 s cuts to a random shot of the
same car from a table: mode 11 (10 of 18), 12 (4), 5 (2),
13 (2, at most 3 s); a shot repeats only if it is 11. The random is reseeded
every frame (`srand(frames + shot time × 10000)`). A shot that runs out
starts the 0.5 s cut transition (below) on its last frame, and the next
shot is picked on the frame after. CHANGE_CAMERA goes back to
the near chase and stops the director.

- **11, trackside**: a fixed camera
  beside the car's line clamp(speed, 10, 50) × 800 cm ahead (8 s of travel),
  within ±10 m of it and 1–3.5 m up (pulled in front of walls, nearer while a
  wall hides the car); it cranes up or down over π s, pans after the car with
  a lagging operator's pan and zooms from a random 0.1–0.8
  towards the distance's (0.9 within 10 m, 0.1 beyond 20 m); the shot ends
  about 1 s after the car is past it or hidden.
- **12, tracking**: from ±10 or ±30 m along the line to
  another such place over π s, rising and swinging 2 m aside mid-move, led by
  the car's velocity when near, blended 0.85 a frame; FOV scale 0.7.
- **5, bumper**: on the car at (0, 40, 130), looking back from
  (0, 40, −85) while a car is in its slipstream; the chase camera's zoom.
- **13, road**: 10 cm above the road 30 m ahead on the line,
  facing the car (the first shot after the finish) or either way, pitched
  0.3 rad up, FOV scale 1.2; a car passing close kicks a rumble, and the
  screen goes black while one is over it.

The shots look at the followed car averaged with its slipstream pair (the
car it is in the slipstream of, and the one in its own), a change eased in
over 2 s as `(1 − cos πt)/2`; in mode 13 the view goes black while a car is
within 0.3 of the near radius of the camera (the HUD draws an opaque quad;
the port blacks the whole view, the quad's rect being open).
The port: `game::TvCamera`. Not ported: the sound dips;
the car's size for the "too close" tests is a GUESS (250 cm).

### Replays

Every replay, the results' REPLAY and the attract demo alike, starts with
the race put back on its grid, and with it each view's camera reset onto
its car and its director restarted: on the trackside camera ahead on the
line (mode 11) for 9999 s, placed at once and cut to on the first frame,
whatever the view showed before. Mode 11 still ends its shot as the car
passes, and the director picks on from there. (Every race view has a
director from its start, so the demo's too.)

## Cut transition

At the intro's cuts (over 1 s) and the TV shots' (over 0.5 s) the game
keeps every frame's image from the cut on, and draws the previous frame's
image over the frame shown, its progress p running from 0 on the cut's
frame (nothing drawn then) to 1. The previous image is blended in (as
alpha over) by an alpha from an 8-triangle fan over the screen: 1 − p at
the centre and the four corners, p × 0.7071 + p × 0.2929 / 255 at the edge
midpoints (as compiled, the second term not scaled to 255), straight
between, each truncated to a byte. The image is the frame's scene as
rendered, before the exposure's gain. So the first frame after a cut is
mostly the old shot in the middle and corners and the new one at the edge
midpoints, and the rest of the time each frame takes part of the frame
before it (a one-frame ghost of the same shot). Port: `play::MotionBlur::present` (its kept images), fed by
`game::TrackIntro::cutTransition` and `game::TvCamera::cutTransition`.
Mode 11 cutting its own shot short keeps the transition; the game's other
way of cutting a shot short also skips it (that path is not in the port).
The replay's first frame cuts at once ("pick without transition"); its
NEXT CAR holds the old eye a frame on the new car (mode 8, length 0), then
the shot runs out and the transition plays as above. The port runs the transition (and the
director's frame between a shot running out and the next) per drawn frame,
as the game at 60 fps; above that the old shot's frame is shorter.

## Open

- The cut transition against the game frame by frame: a 30 fps video of
  the game's intro shows the first frame after a cut as about an even mix
  of the two shots, the code's fan the old shot at the centre and corners
  (a 60 fps capture would settle it).

- Which point of the car the look target uses.
- Modes 3 and 4 (in-car views), 8, 14 and 15 (replay and finish cameras);
  5, 6 and 11–13 are ported (`game::ChaseCamera`, `game::TvCamera`).
- Whether the car's matrix the camera follows is the model origin (the port
  uses `physics::Vehicle::placement()`).
