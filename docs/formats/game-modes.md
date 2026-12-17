# Game modes: Arcade, Career, Custom Race

The game's three single-player modes all end in the same thing: a race
setup (a route, cars, laps, time of day, weather) run by the race code.

**Status:** Arcade races are parsed (`src/assets/arcade_races.*`, checked by
`assetcheck`) and run (`game::RaceSession`): `viewer race <n>`
drives one, `racecheck <folder>` runs all 75 without graphics with every car
on the game's AI (`game::AiDriver`, [opponents.md](opponents.md)), and every
car finishes every race. Career (CMS, [career.md](career.md)), Custom Race,
the arcade's unlocks and the saves are ported too; what each still lacks is
in the [roadmap](../ROADMAP.md).

## Arcade (`arcaderaces.txt`)

In `scripts.dat`. Text, `Key values…` lines, `;` comments. The file's header
comment lists the values: types, times of day, weather, the eight crews
(drivers 1–8).

`[Race] n` … `[EndRace]` (75 races):

| Key | Meaning |
|---|---|
| `Type` | `Circuit`, `P2P`, `Sprint`, `ShowOff`, `Speed`, `PerfectLap`, `TimedLap` |
| `Location` | A route world without `.wld`, any case: `Engstrom_r1` is `Engstrom_R1.wld` in `tracks/Engstrom District.dat` |
| `NumLaps` | Laps |
| `Car driver car modLevel` | `Player` or an opponent 1–8; the car id (`cars/<id>.dat`, `dynamic_<id>.txt`); mod level 0 stock … 3, 4 prototype |
| `Time` | `Morning`, `Afternoon`, `Evening`, `Night` (any case): the track's time-of-day lighting |
| `Weather` | `Dry`, `Wet` |
| `Challenge` | The target, by type: mph, seconds or a show-off score |
| `DevChallenge` | A marker without a value (15 races): the development team's series |
| `AILevel` | Opponents' level (e.g. −20) |
| `ExtremeNitro` | A flag on races 71–75 |
| `CarColour` | The player's paint: base rgb, metallic rgb + shine, pearlescent rgb + shine (0–255; shines 0–1; 2 races leave out the last shine) |
| `CarDecal`, `CarWheel` | Type and rgb |
| `CarNeon` | rgb |

`[UnlockTracks] n` … `[EndUnlock]` (11 levels): `Track` and `BonusTrack`
locations. `arcadeunlock.txt` lists cars by level (`Level ; H`, `Car punto`,
…), `arcadecollection.txt` their colours; progress is saved to
`ArcadeUnlock.sav`.

### Series and progress

The races fill **series of five in file order** (the number after `[Race]`
is not used): races 1–55 the eleven normal series ("NOVICE SERIES" ..
"GRAND FINAL SERIES", english.txt 1888–1898), 56–70 three developer series
(1943–1947), 71–75 the Extreme Nitrous series (1948–1952). Each race is
locked or not and completed or not.

- **Fresh**: every race locked but the first series' races 1–4.
- **The series list** shows the normal series always, the developer and
  Extreme Nitrous series only once open; a series whose first race is
  locked cannot be entered (the `NO` sound). It reopens on the series last
  chosen and shows "n / 5 Completed" (once race 5 is won, a green
  "Completed").
- **The race list** shows "n TYPE" for each race (a circuit on a
  point-to-point route reads POINT-TO-POINT; the challenges by their own
  names), a tick on each completed race, locked races disabled, and opens
  on the first race neither completed nor locked.
- **A win** (below) ticks the race. Races 1–4 all done unlock race 5 ("UNLOCKED
  FINAL RACE"). Three of a normal series' five done unlock the next normal
  series' races 1–4 ("NEW SERIES UNLOCKED"). Race 5 won the first time:
  "SERIES COMPLETE". Every normal race done: the developer series open
  ("ARCADE COMPLETE!"). The Extreme Nitrous series opens from career, not
  here. After a race that brought such news the arcade results window shows
  it (`arcade_results`); otherwise the race list comes back.
- **Won**, judged as the player finishes (each live run; a later retry or
  replay does not take it back): a circuit or point-to-point finished
  first; a sprint first in the standings after its last heat; Show Off a
  score strictly above the target (Open: the decodes disagree on how the
  score is rounded first, truncated or rounded; the port truncates). A
  challenge (timed lap, perfect lap, speed) is won as its results window
  opens, when its lap was completed without a failure (CHALLENGE
  COMPLETED); a failure cannot come after the line.
- **The loading screen** (`arcade_loading`, with the spinner over it):
  before a race the series' art (`UI_ARCADE_IMAGE<n>`) and a tip by the
  race's type; on the way back (the results' CONTINUE, ABANDON RACE, or
  leaving the replay) the window's own art (`UI_ARCADE_LOADING`) and a tip
  again, for three frames and while the front end loads; then the menu
  music starts and the race list (or the arcade results) comes.

### The race list's car and map

**The car** (`CAR3D`): the race's car as the list builds it (its parts one
level below the race's, its livery), from the menus' copy of the car
(`cars/<car>_ui.dat`), lights off, the front wheels turned one way, the
other or straight (at random), turning about the vertical at 0.4 rad a
second from 2.64 rad (the nose comes in towards the camera's left and swings
round to face it), over `arcade_shadow` (a 6.2 m quad at the floor, a soft
white oval at 56 % with a dark contact shadow, drawn unlit and blended) with
the car's reflection under it (the car again, flipped through the floor)
and, when fitted, its neon (`gen_neon`, the car's footprint widened 1.25 and
lengthened 1.1, in the neon's colour, added). Drawn in that order:
reflection, car, disc, neon. Camera at (0, 180, −760) cm looking at
(0, 20, 0); the lens of a 3D view ([ui-windows.md](ui-windows.md#3d-views)) at a zoom of
0.6; lit by `atmospheres\arcadecars.atm`. A new
selection fades the view to black (the window's `FADEBOX`, alpha 1 −
visibility; visibility −2 a second), swaps the car and fades it in (+2 a
second); the window opens at 0.6. The car's name with its bhp
([car-dynamics.md](car-dynamics.md#upgrades), "Power").
Port: `play::TurntableView` (open: how a menu view applies its atmosphere's
lights, whether the car reflects an environment there, the draw order's
blending; the car looks darker than in the game's video).

**The map** (`MAP3D`): the whole city (`angel_city`; its root's own mesh is a
placeholder) and one route model per race of the series
(`ui_<location>_gui`: a ready-made yellow ribbon, `ui_map_yellow` 236 236 0,
blended without depth writes, and a hidden `centre` node). Only the
selected race's route shows; on each selection it drops from 200 m to
2.5 m above the city at 150 m a second. The camera orbits the route's
centre at 2.4 km, pitched −0.4 rad (the game's angle; the camera above),
turning by itself at 0.3 rad a second with no input, and glides a tenth of
the way to its place each frame after a selection. Same lens as the car;
near and far 3999 and 5 000 000 cm; lit by `atmospheres\map.atm` (its fog
gives the haze). Port: `play::RoutePreview`. The orbit starts at heading 0 as the window opens. Its haze is the atmosphere's fog, as in a race. Open: which
input device turns the orbit.

The route lines of the race list come from the route table the lap records
use ([race-hud.md](race-hud.md#lap-records)): 12 routes per district in a
fixed order (R1–R4, their reverses, cruise, sprint, point-to-point and its
reverse), so a route's district is (slot − 1) / 12, its name english.txt
576 + that ("Angel North Central" .. "Super Speedway"), and its number
(slot − 1) mod 12 gives "ROUTE n", "ROUTE n" + "Reversed" (127), "Showoff"
(599), "Sprint" (600), "Point-to-point" (601) or "Point-to-point (r)"
(1972). Port: `game::ArcadeProgress` (kept for the session; the profile's
progress is not read yet).

### Running a race

Every route's racing line (`.spl`, see [track.md](track.md)) is a loop.
Routes marked `ROUTETYPE POINT2POINT n` (point-to-point and sprint routes)
finish at point `n`: the line runs on past it and back to the start, but
that stretch is not a road. On every one of them it crosses the route's
walls (`.cld`), and only past point `n`; circuit routes' lines cross none.

### Race progress

How the game counts laps and the finish (every car, every
frame; the port: `game::RaceProgress`, `src/game/race_progress.*`). It
measures on the file's own points of the `FAST` line (line 0; `ATTACK` is 1,
`CENTRE` 2, by the order of the `.spl`'s splines); every route's three lines have the same number of
points.

**The points** (built after loading the `.spl`): each point gets the
direction from the point before it (point 0: from the last), unit length in
3D, the length of that step, and the distance round the lap (0 at point 0,
then adding each step). The loop's length is the last point's distance plus
point 0's step.

**Each update**, with the car's position `p` and the point it is heading
for `next` (0 at the start, the car on the grid behind point 0):

1. **Back:** unless it is a point-to-point race heading for point 0: if `p`
   is behind the previous point's plane (`(p − q)·dir < 0` in plan view)
   and nearer to it in plan view than to `next` in 3D, it heads for the
   previous point again; back to point 0 that way takes a lap off.
2. **Forward:** `d = (p − next)·dir` in plan view; past the plane (`d > 0`)
   the car heads for the point after (one point per update), and the
   fraction of the step done is `1 − clamp(−d / step, 0, 1)` (0 just past).
3. **Laps:** heading into point 1 (over the start) or, on a point-to-point
   route, into point `n + 1` (past the finish) adds a lap. The first is lap
   1; the car finishes when `laps − 1` equals the race's laps, and it
   joins the finishing order.
4. **Distances:** round the lap: the previous point's distance + step ×
   fraction; the race: laps × loop + that (on the grid, before lap 1, just
   the lap distance, so it runs on smoothly over the start). Going
   backwards: the lap distance went down since the last update (reset at a
   lap).
5. **Wrong way** (the HUD's WRONG WAY): once the start countdown is over
   (never on the grid, where the flag keeps its value), the car faces away
   when its horizontal heading dotted with the line's direction a look-ahead
   distance ahead (as the AI steers by: docs/formats/opponents.md,
   "Steering") is below 0.3. Facing away for over 1.5 s sets the flag;
   facing along clears it and the time at once. Not the going-backwards
   flag: a car creeping back on the grid is not going the wrong way.

**Times** (every frame once the start timer is 0, until the
car finishes): the race time and the lap time run. The
first crossing of the start does not reset the lap time, so lap 1 includes
the run-up from the grid. At each later crossing the lap is done: if the car
has not finished, a lap faster than the best (0 for none) becomes
the best (and the race checks it against the track record); the lap time goes back
to 0 unless that was the last lap. The same timer step ends the challenge
races: TimedLap and PerfectLap when the lap time passes the challenge
time, Speed on the target speed. The port:
`RaceProgress::update` (its `clock`), `lapTime`, `bestLap` (and `lastLap` for its HUD); the
challenges in `game::RaceSession::setChallenge`.

**Splits**: five per lap at the FAST line's points 0, n/5, 2n/5, 3n/5 and
4n/5 (n its points; set while the points are built, before the
bends), kept on the route, each with the first point, the
race time and the car of the last stamp. A car's next split is
passed when its next point reaches the split's point (and not yet the
next split's); the start line is split 0, which only the first crossing
passes, since a timed lap starts the count again at 1
(in the progress update):

- After the start line, the lap time there against the best at that split is the delta (0 the first time) and the HUD
  shows it. Crossing the line, the delta is the lap time against the best
  lap.
- A lap counts for timing (best lap, the lap time reset) only after all
  five splits, or on a point-to-point route: turning back before them
  keeps the lap's time running.
- The player's car stamps every split, and at a split after the line
  learns its gap to the car ahead when the last stamp there was a
  car ahead of it in place. Another car going through a split the player
  stamped, while behind the player, gives the player its gap behind; it stamps the split itself only when it is ahead of the
  player.

The port: `RaceProgress` (`passedSplit`, `splitDelta`, `lapTimed`),
`RaceSession::stampSplit`, the HUD's SPLIT1, CARAHEAD and CARBEHIND. Route
"zones" are the driving aids' bends ([race-hud.md](race-hud.md#driving-aids)).

**The finish of a point-to-point route**: crossing the start counts lap 1
and passing point `n` lap 2, which ends a 1-lap race. On a point-to-point
route the race is always 1 lap: the race manager takes the laps from the
race setup (`NumLaps`) unless the route is
`ROUTETYPE POINT2POINT`, when it takes 1. So
races 21 and 24, "Circuit" with 3 laps on point-to-point routes, run once to
point `n`.

**Places** (each frame, after every car's update): all cars sorted by race
distance, furthest first (finished cars are in
the sort too), and each car still racing takes its position in that order
(it also keeps the place before). A finished car keeps
its place in the finishing order. The port: `RaceSession::places`.

**The start** (counted down each frame): the race manager's timer holds the cars on the grid until it runs out. Race setup
sets 14 s (4.005 s for ShowOff, 4 s in other modes) and 3
counts, but the track intro (camera mode 9, playing
`<route>_intro.cam`) parks it at 99 s while it plays and sets **6 s** when it
ends (also when the `.cam` is missing), with the pre-start camera (mode 10).
Below 4 s the race camera takes over. Each time the timer drops below the
counts left, the airhorn sounds (44 kHz) and the count goes down: at 3, 2 and
1 s left; at 0 it sounds "go" (55 kHz). The port holds 6 s and shows 3, 2,
1 in the last three (`RaceSession::kCountdown`, `countLeft`) and sounds
the airhorn with them (`game::RaceAudio`). In the
viewer an arcade race plays the intro and the pre-start sweep first and
starts the session when the race camera takes over, with 4 s left
(`RaceSession::startCountdown`, [cameras.md](cameras.md#track-intro-mode-9)).

**The grid** (single player): the cars are made from the race's `Car`
lines in file order (`player` or the driver, the car, the mod level; the
player's line is first in all 75 races) and then placed on the `.spl`'s
`GRIDPOINT`s backwards: of N cars, car i (from 0) takes point N − 1 − i.
So **the player starts on the last point** and the last line's car on the
first (the front: race 1's grid in the original shows the player behind
the others). In a Sprint every car moves up one point a heat, the car on
the first point round to the last (point `(N − 1 − i + heat) mod N`, heat
from 0); the results never reorder it. A sprint route's grid points are
lanes side by side (a short race, so an equal start), so each heat every
driver takes the next lane over. The heats reset the cars in place;
RESTART goes back to the first heat's grid. In the career each car takes
point i instead. Port: `RaceSession::placeOnGrid` (a replay keeps its
heat).

**Not decoded yet:**

- the start (decoded: [opponents.md](opponents.md#the-grid)): the AI's
  controls go onto the car squared (throttle), cubed (brake), clamped
  (steering); the race clock's first 5 s from the go hold back the AI's
  driver-mode skill and throttle factors and its throttle ramp, nothing
  else;
- opponents: see [opponents.md](opponents.md); the port has the game's AI
  but for the pieces its sections list (the oversteer correction among
  them).

### Challenges: TimedLap, PerfectLap, Speed

Race types 0, 1 and 2: solo runs
of one lap, the `Challenge` the target, in seconds or mph.

- **TimedLap**: the lap within the target; the lap time passing it ends
  the run, failed (in the progress's timer step).
- **PerfectLap**: the same, and the first knock that would dent the car
  (damage.md) ends it, failed.
- **Speed**: the forward speed × 2.235 must pass the target within 10 s of
  racing, then stay above it to the end of the lap.

The HUD is `hud_solo`: the record panel shows "TARGET" (line 43) over the
target time, or the speed with its unit; in Speed races its speed box shows
the speed, "SPEED ACHIEVED" (45) when the target is reached, "ACHIEVE
TARGET SPEED" (46) in the 6th, 8th and 10th second before that, and "DRIVE
FASTER" (47, 1.5 s) within 15 mph of the target after it. At the end
`hud_race_complete` says "CHALLENGE COMPLETED" (381) over the best lap or
"CHALLENGE FAILED" (382); then `hud_challenge_results` the verdict and why:
"OUT OF TIME" (378), "CAR DAMAGED" (377), "YOU ARE TOO SLOW" (379),
"TARGET SPEED NOT REACHED" (380), or the best lap ("WELL DONE", 376, for
Speed). The port: `RaceSession::setChallenge`, `finishReason`.

### Sprint

Race type 6, a drag:

- **Manual gears only** (english 73): the player's automatic gearbox is
  off. Every gear change is judged against the
  power band's top: within 150 rpm "OPTIMUM CHANGE" (78), below "EARLY
  CHANGE" (79), above "LATE CHANGE" (80); feedback only. No shift light (the
  HUD hides `GEARLIGHT1`), no driving aids or splits.
- **AI**: nitro on straights from 5 m/s, in short bursts; at most 4 cars.
- **Heats**: three offline, one in a network session; the grid moving
  round a point each heat (see "The grid"), "HEAT n / 3" (554) for 4 s at
  each start. Each heat gives 6, 4 and 2 points to the first three;
  points and race time carry over. At the finish the camera stays on the
  chase view and `hud_sprint_results` opens at once: a row per car, its
  place, driver, crew, car and "points - (time)"; OK shows NEXT HEAT, OK
  again starts the next heat; after the last the rows are the standings by
  points, ties by total time.

Not found: a launch control or a lane lock (the search was not
exhaustive). The port shows a heat's rows with the points so far and the
heat's time (GUESS), and the series ends by quitting the viewer (no front
end); gear changes into or out of neutral and reverse are not judged
(GUESS).

### Show Off

The arcade ShowOff races are the game's race type 4, internally "Cruise"
(the career's SHOW OFF events too): three minutes alone on a cruise route, scoring stunts. Laps end
nothing (9999), the start is 4 s, the run ends at time up; the arcade race
is won by a score strictly above its `Challenge`.

- **Moves** (english.txt 339 + id), checked every frame:
  - held: **High Speed** (top gear near the top of the revs, or past
    200 km/h; speed × 0.01 a frame), **donuts** left/right and reversing
    (tyres smoking, under 10 m/s, 20 reversing; ≈ 2.5 t² over t s, after
    2 s), **Drift** (5.7°–45° slip above 20 m/s; 5 × the slip a frame) and
    **Nitrous Drift** (the same with nitro, 25 ×);
  - at once: **Bootleg** 75, **360** 500, **180** 200, **Boomerang** 300,
    **J-Turn** 150 (handbrake turns judged by yaw rate, reversing and the
    direction before and after).
  Every amount × the combo × the car multiplier.
- **Chain**: points go into a pot, banked into the score 3 s after the last
  move (5 % a frame); a crash past 10 m/s of change in a frame (Wipeout!,
  Mega Wipeout!, Crash 'n Burn!) loses the pot and 5 / 10 / 15 of the combo.
- **Combo** 1–25: +1 for a move different from the last (worth 10 or more);
  after 20 s without one it drops one every 2 s. Each time it reaches 25, the
  message "MAX COMBO MULTIPLIER" (1915) shows for 2.5 s. **Boring!!**: past 30 s of
  donuts or of High Speed in the session, those count against.
- **Specials**: nine sequences of the last four moves (Super Donut, Double
  360, Chain Drift, Max Speed 360...), worth 250–2500 and a combo bonus,
  halving each time.
- **Car multiplier**: the car's value × 0.00005, 1 to 3, then × (1 − its
  body damage) when the car has a damage grid (a career car's, from its
  save; [career.md](career.md)), at least 0.3. The value is the car's own
  plus its customisation: body kit, vinyl, neon and performance parts
  ([car-defs.md](car-defs.md#car-value)).
- **HUD** `hud_cruise`: SCORE, MOVE POINTS (the pot), COMBO (blinking as it
  changes), the time left, the list of moves (names only: the window's points
  column `MENUPOINTS` is placed off the top of the screen, black on a clear
  box, so a move's points are seen only in MOVE POINTS); at the start "TARGET SCORE"
  (777) with the target written with thousands commas (25,000; so are the
  time-up score and the final score) for 8 s and "CAR MULTIPLIER x1.0" (776) for 5 s. At time up "TIME
  UP" (83) with the score, then `hud_cruise_results`: FINAL SCORE, RETRY,
  REPLAY, CONTINUE (no records table).
- **Record**: the RECORD panel (`TOPSCORE`) shows the route's top score
  from the records file (a cruise route's entry holds the score where the
  others hold a lap time; 0 for none), as plain digits, and follows the
  live score once it is past; it never fades. At the results a score
  strictly above the record (both truncated) replaces it, with the
  profile's name and the car's id, without a name entry. The port shows
  the panel and writes a new record to its own copy of the records file
  ([race-hud.md](race-hud.md#lap-records)).
- **Sounds** (the race UI bank `ui/race/race`): `Count` as the score
  changes and `Swoosh` as the move points rise, together no more than once
  every 0.05 s; `click` when the combo goes up (a drop, by a crash, is silent: the
  combo only flashes, seen in the game); `warning` once a second over the
  last ten seconds. The crowd's shouts are under the zones above.
- **The soundtrack's dip**: a level, 1 at the start, eased 20 % a frame
  towards 0.9 in the first 4 s of a cheer or boo (moods 3–5) of the crowd
  the car is with, else towards 1. With SFX over half, the soundtrack's
  volume is set to MUSIC × the level every frame; the speech update after
  it then moves it 0.12 of the way back to MUSIC (at 60 frames a second)
  unless a line is playing. So a cheer dips the music to about 0.91.

- **Bonus-move zones**: the marker nodes named `Move…` in the route's
  cruise file. `CRUISE_MOVE` (MaxSpeed, Doughnut, UTurn, m360, m180, JTurn,
  Drift, Boomerang; whole names, any case) is the move; done inside its
  zone it gives combo +5 ("BONUS MOVE!", 1912, shows combo × 1000, never
  scored). The HUD's BONUS MOVE panel is always there; the zone's move
  name (english 1562–1569 by `CRUISE_MESSAGE`: HIGH SPEED, DONUT, BOOTLEG
  TURN, 360, 180, BOOMERANG, J-TURN, DRIFT) flashes in it, a quarter second
  on and off, while the car is in a zone not yet done. A zone done is no
  longer entered. With every zone's bonus counted (`CRUISE_CROWD` set) "!!!
  Crowd Pleaser Super Bonus !!!" (370) gives combo +25: never on the tracks
  with crowd-only zones (`MOVE_CROWD…`), which are all three arcade ones.
  `CRUISE_NAME` and `CRUISE_DIFFICULTY` do nothing.
- **Crowds**: each `GROUP_CROWD…` marker under a zone is a crowd. While the
  car is in the zone, every 0.5–4.5 s it shouts from the zone's marker
  (3D, volume 1): one time in eight, while the zone is not done, the call
  for its move (the `cruise` bank: `hk_doughnut`, `hk_jturn`…), else a
  random shout of its mood: idle (whistles, airhorn), "ohh" while a move is
  armed, laughter at a give-up, cheers at a move done or at the start, boos
  at a wipeout (`hk_*` in `3d.cfg`); at most four start at a time.

The port: `game::ShowOff`, stepped by `RaceSession`, its zones from the
track's markers (`game::loadShowOffAreas`, no graphics: the viewer, racecheck and
replaycheck alike), the crowds in
`game::RaceAudio`; the move list by name only, as the game shows it; the
multiplier's wear factor (a career car's saved body damage,
`ShowOff::carMultiplier`); the soundtrack's dip (`ShowOff::musicLevel`).

## Career ("CMS")

The career mode: its data files, rules and screens are in
[career.md](career.md); its save in [saves.md](saves.md#cmsglobalsav).

## Custom race

The main menu's CUSTOM RACE is the game's one single-player race outside
arcade and career (there is no separate quick race: the `instant` and
`instant_selgears` windows have no code). It unlocks nothing; after the
race the game comes back to the car groups.

- **The car group** (`instant_manu`): GROUP G .. GROUP A and ALL CARS, the
  groups of `arcadeunlock.txt` by position (`Level` starts one, `Car <id>`
  adds a car; the file's `; H` .. comments are one letter off the menu).
  CARS IN GROUP lists the highlighted group's cars, the locked ones
  disabled, centred on the pane (the list selects its middle row, n / 2,
  and draws every row about it; no scrolling, UP / DOWN do nothing); ALL CARS reads "ALL CARS" (english.txt 1910). The first visit
  opens on the first group with an unlocked car. Opening it puts every car
  back to stock.
- **The car** (`instant_selcar`): LEFT / RIGHT the group's cars (round the
  end), UP / DOWN the colour (the palette of `cardefs.txt`; each car first
  shows its own colour, [car-defs.md](car-defs.md#default-colours); the
  screen's place in the palette starts at entry 0 each visit, so the first
  UP gives entry 1 and the first DOWN the last; a car keeps the colour
  chosen until the game is closed; **Open:** whether a race changes it; each
  change also draws the car's HUD colours at random from the
  `[DialColour]` list, [car-defs.md](car-defs.md#hud-colours), kept with the
  colour; the race's HUD shows them, as the code reads and the game shows,
  2026-12-17), SELECT2
  (Page Down) AUTO-MOD: every category a part of level 2 (Competition),
  SELECT3 (Tab) CLEAR MODS, SELECT4 (F2) PROTOTYPE-MOD: the best parts,
  offered (the `PROT_` elements) only once every normal arcade race is
  done. "n BHP" is the car's power as modded. It opens on the car last
  shown in the group, or the group's last unlocked car if that one is
  locked. OK on a locked car: the `NO` sound; on an unmodified one the box
  "AUTO-MOD CAR?" (2014): YES mods it and stays, NO goes on. On the
  screen: the maker's logo (`ui_<maker>`, from cardefs.txt's MANUFACTURER)
  and the country's flag (`ui_flag_japan`, `ui_flag_euro`, `ui_flag_oz`,
  else `ui_flag_usa`; config/car-flags.toml), the car's name, "<n> bhp"
  (english.txt 484) and its drive, FWD, RWD or 4WD (1830–1832, by the
  game's car class); a locked car shows the red LOCKED box and text, the
  rest as for an unlocked one. (The `<car>_logo` textures are badges on the
  car's body, not the screen's.) A maker without a logo hides both (the
  port's choice; the game leaves the last ones).
- **The race type** (`instant_seltype`): RACE, SPRINT, SHOWOFF (the
  `cruise` item), SOLO; it opens on the last race's type.
- **The setup** (`instant_setup`): one bottom menu, page after page, over
  the city map; the highlighted item is the choice at once.

  | Type | Pages (SELECT) |
  |---|---|
  | RACE | district, route, laps, time of day, weather, cars (a point-to-point route skips the laps) |
  | SPRINT | district, time of day, weather, cars |
  | SOLO | district, route, time of day, weather |
  | SHOWOFF | district |

  BACK goes a page back (a race's time of day back to the laps, even after
  a point-to-point route), from the first page to the race type. The
  districts are those with an unlocked route of the type (a sprint route,
  a cruise route, else a circuit or point-to-point); the routes, the
  district's `.tdf` routes but cruise and sprint ones, unlocked, no
  point-to-point for SOLO: "ROUTE n" (its place in the `.tdf`), "ROUTE n
  Reversed" (counted among the reversed ones), "POINT-TO-POINT
  (Reversed)". Laps 1..6 (3 to start), time MORNING .. NIGHT and weather
  CLEAR / WET (the last ones chosen; MORNING and CLEAR the first time; a
  show off is always morning and clear),
  cars 2..6 ("n CARS"; 5 opponents to start), 2..4 for a sprint, at night
  or in the wet; a sprint starts on 3 opponents. A sprint or show off
  takes the district's first sprint or cruise route. Each race type then
  runs as arcade's: a race is a circuit race of its laps (also on a
  point-to-point route: Open how the game ends that), a sprint three
  heats with manual gears, a show off its 3 minutes.
- **SOLO** (race type 3): a practice run that never ends. The player alone
  on the route, 99999 laps, no track intro (the start timer 4 s, the
  countdown as a race's), the `hud_solo` window: TIME the lap's time, RECORD
  the route's lap record (never faded); no lap count, place or best lap.
  From the second line crossing each lap is timed and the best kept, with
  the lap messages (NEW LAP RECORD, FASTEST LAP, LAP COMPLETE; never FINAL
  LAP). No time limit, no finish, no results, no replay recorded: the run
  is left only through the pause (CONTINUE, RESTART: in place, 4 s; OPTIONS;
  ABANDON RACE: back to the groups). After a YES to RESTART or ABANDON the
  run's best lap goes into the lap records if it beats the route's (Open:
  the music, a best lap's message, SPLIT1 with one car).
- **The grid**: the player, then one opponent per car chosen, driven by
  crew 1, 2, ... (their leaders, as arcade's drivers). Each is a random car
  of the player's group (locked ones too; a car may come twice): stock
  behind a stock car, the best parts behind a prototype-modded one, else
  every category a part of a random level 0..2; a random palette colour.
  A car more than 1 bhp above the player's is drawn again, 20 times at
  most in all.
- **Unlocked**: the game keeps its own car and route locks, set as the
  arcade goes on; a normal series open unlocks the routes and player cars
  of its races 1-4 and its `[UnlockTracks]` block's `Track` routes, its race
  5 unlocked that race's route, its race 5 won the block's `BonusTrack`
  routes, and a race completed the car driven in it. (Open: a car race 5's
  unlocking also unlocks.)
- **Loading**: `custom_loader` with the spinner (`custom_loader_anim`) and
  a tip as arcade's (front-end.md, "Loading tips").

The port: `game::buildCustomRace` makes the race as an arcade race
(number 0, the parts levels and colours on its car lines) and the race
runs as arcade's; the locks come from the arcade progress and the
player's save (`game::ArcadeUnlocks`, [saves.md](saves.md)); the districts are `config/custom-race.toml`'s,
named by english.txt 576 on (Open: the game's own district captions, and
its ninth district). Also the port's own: a car's starting
colour (a random palette colour, kept for the session), and the reversed
routes' numbers (counted among all the district's reversed routes, locked
ones too: Open whether the game counts only those it lists). A custom
race's replay records race 0, so it cannot be loaded again by number.
