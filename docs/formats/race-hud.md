# The race HUD

How the game (Patch #1) fills its in-race HUD windows, and what the port
(`game::RaceHud`) does of it. The windows themselves (`.ui` files, fonts,
drawing) are in [ui-windows.md](ui-windows.md); the map in its "The race
map" section.

## Who fills it

The game's race HUD opens the windows for the race and one
handler object serves hud_race, hud_sprint, hud_solo,
hud_split and hud_cruise. When a window opens it finds the elements by
name and sets their colours, units and what starts hidden; every frame it
fills in the values; it also handles the window closing.

Elements are found by `Sprintf("NAME%d", player + 1)` and a case-insensitive
compare with the element's name; an element a window lacks is skipped.

Which window: one player, circuit and point-to-point races hud_race,
sprints hud_sprint, challenges hud_solo (with hud_challenge_results), a
custom race's SOLO run hud_solo alone, cruise the cruise windows; two
players hud_split. Race types (race settings +4): 0 timed lap, 1 perfect
lap, 2 speed, 3 solo (custom race), 4 show off (the cruise windows), 5
circuit, 6 sprint, 7 point-to-point.

## The values

Race progress is the car's progress object
([game-modes.md](game-modes.md#race-progress)).

| Element | Shows | Port |
|---|---|---|
| POS1 | place `"%d"`; `"-"` until the car first crosses the start (no lap counted yet) | yes |
| POSTH1 | english.txt 37–40 "st", "nd", "rd", "th" for 1st–3rd and 4th–6th; empty past 6th | yes |
| POSNUM1 | `"/%d"` cars in the race | yes |
| LAP1 | `"%d"` of min(lap being driven, race laps); `"-"` before the first crossing | yes |
| LAPNUM1 | `"/%d"` race laps | yes |
| TIME1 | this **lap's** time (not the race's) | yes |
| BEST | best lap, 00:00:00 until one is done | yes |
| LR_TIME1 | the route's lap record (below); 300 s (none) prints `--:--:--` | yes |
| WR_TIME1 | world record: hidden without online stats | hidden |
| SPEED1 | `"%03d"` of the forward speed, ×2.235 mph or ×3.6 km/h by an option | yes |
| MPH1 | english.txt 1494 "MPH" or 1495 "KPH" | yes |
| GEAR1 | the gear: "R", "N", "1".."6" | yes |
| GEARLIGHT1 | hidden every frame | yes |
| REVS1 | dial at rpm / PowerRangeMax, up to 1.2; past 97.5% of the torque curve's last rpm it flickers 1.1 / 1.15 each frame | yes |
| TURBO1 | hidden without a turbo; 0 in neutral; else a ramp over the first tenth of the power band (its second factor not decoded) | ramp as read |
| NOSMETER1, NOSBG | hidden without nitrous; nitro left / 15 | yes (no car has nitrous yet) |
| COUNTDOWN1 | see below | yes |
| WRONGWAY1 | caption "WRONG WAY", alpha fading in and out over 1 s while the car goes the wrong way | yes |
| MSG1 | 2 s messages (below) | lap messages |
| SPLIT1 | at a split or a timed lap: "SPLIT ±time" (the lap time against the best there), red slower / green faster, 2 s, fading in the last second; not in sprints | yes |
| CARAHEAD, CARBEHIND | "CAR AHEAD time" / "CAR BEHIND time" ([game-modes.md](game-modes.md#race-progress), splits), white, 3 s | yes |
| DRIVERAID1, curve arrow | with the driving-aid option: "SLOW DOWN" / "BRAKE NOW!" over the line's advisory speed, a green/yellow/red arrow before bends ([below](#driving-aids)) | yes |
| RIVAL0..4 | "behind you" triangles, below | yes |
| RESPECT… | career only | hidden |

Elements no code fills are hidden by the port too: the replay's
`RP_*` (another handler's) and `DPAD1..3` / `DPADCONTROL01..03` (no code
looks them up by name; the photos of the game never show them).

**Digital readouts** (`ds_digital`: TIME, BEST, LR_TIME, WR_TIME, and the
speed through the shared font) are fixed width: every character but a space
advances 12 × screen width / 640 pixels (set when the window opens; see
[ui-windows.md](ui-windows.md)), which spreads "00:08:20" across its panel.

**Time format**: `"%02d:%02d:%02d"` of minutes, whole seconds
and frac(seconds) × **99**, truncated (a startup CPU check can switch the
conversions to round-to-nearest; which machines take that path is open).

**Record panels**: in circuit and point-to-point races the RECORD panel
(`DIGITAL_BG_RECORD1`, `LR_TIME1`, `LR_LAPTIME1`, and the world record's)
shows for 3 s from the start and 4 s after each lap, fading in over the
first and out over the last second (alpha 4 − t above 3 s, t below 1 s).
The timer counts once the race clock runs, so the panel shows on the grid
and fades 2–3 s after the start. Other races keep it.

**Countdown**: the game keeps the next count n, starting at the start
timer's whole seconds. When the timer drops below n it shows `ui_start_03`,
`_02` or `_01` for n = 3, 2, 1 (larger n just counts down) and n −= 1;
`ui_start_go` when the timer is 0. Each image starts as a point at
(0.5, 0.25) of the screen and grows by 0.5 screen a second each way, centred
there; white, its alpha 1 − 2 (w − 0.125) once w > 0.125; hidden at
w > 0.375 (0.75 s). So 3, 2 and 1 show in the last three seconds of the
6 s grid hold, GO at the start.

**"Behind you" triangles** (with the driving aids, below): when the window opens, the HUD makes five boxes the
window file lacks, `RIVAL0`..`RIVAL4`, 0.094 × 0.135 at y = 0.881 with
texture `ui_behindyou`, hidden. Each frame box *i* follows entry *i* of the
player's nearby-car list (in the order the AI uses,
[opponents.md](opponents.md)), whose position in the player's frame is x
right, z ahead (cm). It shows when |x| < 4000, −4000 < z < −200 (2–40 m
behind) and that car is behind in the race too: its race distance
(on a point-to-point route 0 before the start or past
the finish) less than the player's. So a car lapping you gets
none. Its x is 0.5 ± min(|x|, 600)/600 × 0.4 (left for a car on the left),
centred there; its colour the car's (the paint) with alpha
0.8 + z/4000, so a nearer car is stronger. Not in cruise races.

**Messages** (MSG1, 2 s each), on a completed lap: a new world record
(english.txt 760), a new lap record (32), the final lap starting (1771
"FINAL LAP"), the fastest lap of anyone (31), a new best lap (30), else 33
"LAP COMPLETE". Also nitro low below 2 (87) and empty (88), damage (761–763),
and sprint gear-change grades (78–80). The flags behind them, set when a lap
is timed (in the race progress update): a new best for the car (faster than its
best, or its first lap, run-up included), then the race's fastest
(the race keeps the fastest lap of any car:
faster, or the first anyone completes). A gameplay video shows "FASTEST LAP"
on completing lap 1 in the lead.

**The race feed** (circuit and point-to-point races only, one local
player, from 5 s of racing): one 2 s message, with CLICK, the first of
- a car has just finished, any car: "<driver> <CREW> HAS FINISHED" (1774;
  two finishing between updates: only the last);
- a new leader: "1ST PLACE" (1776) when it is this car, else "NEW LEADER:
  <driver> - <CREW>" (1633);
- an AI car has wiped out: "<CREW> <driver>: HAS WIPED OUT" (1775).
The crew is english.txt 117 + crew, upper case ("URBAN MAULERZ"); the
driver the crew member's short name. The race tracks the leader each frame,
down the order with a pause checked at each car: the car in first place is
timed and announced once it has held it 2 s (frame time); an AI car whose
wipe-out flag is up and that was not the last one announced is announced
at once; announcements then pause the tracker for 2 s, counted down 0.02 a
call, not by time. The flag is the AI's own, set in its mistakes' update
for one frame: a spin mistake still under way with the car below 5 m/s
(which ends the spin), or the car facing more than 126° off its line. The
player's car never has it.

The port shows "NEW LAP RECORD", "FINAL LAP", "FASTEST LAP", "NEW BEST LAP",
"LAP COMPLETE", the nitro warnings and the feed
(`RaceSession::leadChanges` and `wipeOuts`, the pause counted per 60 Hz
step, the flag `AiDriver::spun`). Not ported: the lines for the player's
car and crew 0's cars (where the game takes their names is open: the
save's crew 0 and the typed crew name, GUESS), and an arcade driver's own
member name (the port names its crew's leader).

## Driving aids

Shown with the options' `AIDS_BUT` on (the
default). Cruise races have none, sprints neither the arrow nor the text,
the speed challenge only the arrow; going the wrong way hides the text and
shows no new arrow.

**Bends** (found when the route loads; not in the
files): along the FAST line, a point counts when its direction turns more
than 0.1 rad (3D angle) from the one before and the bend so far is under
150 m; points turning the same way (sign of the xz cross product) add up, a
straighter point or one turning the other way ends the bend. A bend of more
than 0.4 rad in all is kept: type 1, 2 or 3 over 0.4, 1.1 or 2.25 rad turning
right, 4 to 6 turning left; its middle is the point halfway to the one that
ended it. Port: `game::findBends`.

**The arrow** (player's car only, at the end of the race progress
update): the bend's type from 2.5 s before its first point (at the
car's forward speed) until the car heads past its middle point
(`game::CornerWarning`). A box the HUD makes when the window opens, at (0.45, 0.185), 0.1 × 0.133:
`ui_arrow01` green (0xff159b02) for type 1, `ui_arrow02` yellow
(0xffe8e003) for 2, `ui_arrow02` red (0xffb90505) for 3; types 4–6 the same
mirrored (the textures point right). Alpha 0.5 while hinted, then a linear
fade to 0 over 0.5 s.

**The text** (DRIVERAID1, on WRONGWAY1's rectangle in `hud_race`): the
advisory speed is max((1 − the line's bend over 6 s) × 105.045,
MINCORNERSPEED) in m/s (the AI's corner speed, [opponents.md](opponents.md#speed), worked out for the player's car too;
`AiDriver::advisorySpeed`). Faster than 10 m/s and over it: "SLOW DOWN"
(english.txt 1844), shaded from white to red over 0–30 m/s too fast; more
than 28.5 m/s over: "BRAKE NOW!" (1845), kept until the text has faded out
and flashing white every other frame (the game's frames: 30 flashes a second
at its 60 fps; the port keeps that rate at any display rate, where a
per-frame swap at 120 Hz blends into pink). It fades in at 0.7/s and out at
2.5/s, plain white while fading out.

## Lap records

The game ships no lap records: every route starts with none, and the
player's laps set them; they are saved (below) and loaded back with the
profile (the records table reads all "none" before a profile is loaded).
When the window opens, the HUD takes the route's record from the
records table, indexed
by the route's place in the game's route table (109 entries; entry 0 is empty, then 12 routes for each of 9 areas:
R1–R4, their reverses, cruise, sprint, point-to-point and its reverse).
The table is compiled into the executable and its order is in no data
file (a track's `.tdf` lists cruise and sprint after point-to-point; the
areas' order appears nowhere else), so the port keeps it as a config file,
`config/record-routes.toml` (`<slot> = "<world>"`; the build copies
`config/` next to the executables). After each lap the best lap is checked against it
(after the world record's check): beaten, "NEW LAP RECORD" (english.txt 32)
and the record becomes that lap.

The records are kept in `SAVE/HS/USERDATA` (in the user's application
data, under `THQ/Juiced`): 4368 bytes, an 8-byte header (meaning open),
then 109 entries of 40 bytes in the route table's order: the holder's name
(UTF-16, up to 16 characters, NUL-terminated in 32 bytes: the profile's
name; "-" for none; the rest uninitialised), the lap time (float seconds;
300.0 for none, 0 on the cruise routes), and 4 bytes (meaning open: 16 in
a set record seen, 0 in the empty ones). Checked against a 1.1 save with
one record set (Engstrom route 1, 46.27 s, shown by the HUD as 00:46:26
and read from the running game's table, slot 49); reader
`assets::parseHighScores`; the viewer's `--records <file>`.

**A new record** (the 4 bytes after the time are the holder's car: its
place in the game's car table, `config/car-table.toml`). The game checks
and keeps one at three moments, with no name entry (the holder is the
profile's name, at most 15 characters):

- the race results' first update: the best lap of the player's car (not
  in a sprint);
- a sprint heat's results: that heat's best lap (every heat);
- Show Off's results' first update: the whole part of the score;
- a YES to the pause's RESTART or ABANDON: the best lap so far.

A lap is a record when it is below the route's and at least 1 s; a Show
Off score when it is above the route's (equal is not). The record goes
into the table at once and a save step follows (the window
`newhighscore_cms`; the file is written by `savehighscores`).

The port: the HUD shows the records from its own copy of the file
(`profiles\HS\USERDATA` in its settings folder), else the game's; a new
record (`assets::beatsRecord`, `assets::putHighScore`) is written to its
copy, made from the game's file the first time (or empty, as the game's
table starts: `assets::emptyHighScores`); the game's file is never
written ([saves.md](saves.md)). A challenge's results check no record
(nothing else in the game submits one).

## HUD colours

The HUD takes the player car's dial colour (panels and text; the garage's "hudcolourmenu", `[DialColour]` in cardefs.txt:
[car-defs.md](car-defs.md#hud-colours)). When the window opens, the HUD gives the panel colour to
REVSBG, MAPGLOW and the DIGITAL_BG_* panels, the text colour to SPEED, GEAR,
TIME, BEST, LR_TIME and WR_TIME, and the larger of the two (as 0xAARRGGBB
numbers) to the rev needle and MSG1. A custom race's car select changes it:
each colour change (UP / DOWN) draws the car's HUD colours, and the race
shows them (seen in the game, 2026-12-17; [game-modes.md](game-modes.md),
custom race). What a car never styled starts with is open.
The viewer takes `--hud-colour n` (default 2, the files' own orange). In
a career race the player's car brings its record's dial colours (the
styling shop's DIALS), as the game's HUD reads them from the car.

## Respect

In a career race the player entered or drives, `RESPECT` shows the respect estimate
(career.md, "Respect in the race") from 10 s into the race (a sprint's 5 s;
not in the intro's race): "+n" above 0, else "n", no separators; green
(0xff28ff28) from 0 up, red (0xffff2828) below. `hud_race`, `hud_sprint`
and `hud_cruise` have it (with `RESPECT_ICON`, `ui_hud_r`); `hud_solo` and
`hud_split` do not. When the value changes it jumps to it and blinks at
5 Hz (0.1 s on, 0.1 s off) for 2 s, the icon with it, and `RESPECT_TEXT`
("RESPECT", `hud_race` only) shows for those 2 s, fading out over the last.

From 10 s on (sprints too; not in Show Off, and no longer once the
player's crew has finished) the race feeds `MSG1`'s queue, each line 1 s,
green (0xff32ff32) for good news and red (0xffff3232) for bad, with no
sound:

| When | Lines |
|---|---|
| the crew's live place changes (every update) | the queue is emptied (what is showing too), then "Gained a place!" (1777) or "Lost a place!" (1778) and "<crew> 2nd" (the crew's name, the place, 37–40) |
| the gap (career.md) moves to another 100 m step (sprint: 20 m), at most once in 5 s | in the lead: "Improving lead!" (1779) or "Pack gaining!" (1780); at the back: "Catching up!" (1781) or "Dropping back!" (1782); from one end to the other both |
| the side bet (a pink slip's too) changes hands | "Winning the bet!" (1783) / "Losing the bet!" (1784) |
| a knock on a rival's car, at most once in 3 s | "Damage caused!" (1785) |

The queue holds 10 lines; more are dropped. The game does not reset the
cooldowns or the last shown value between races; Engstrom starts each race
afresh. **Open:** how `MSG1` uses a line's time and fade.

## The finish

When the player's car crosses the line for the last time (once, on
the progress' finished flag) it becomes an AI car:
input no longer drives it, its AI drives on at skill 1, at most 50 m/s and
without nitro (on a point-to-point route it brakes to a stop). The other
cars race on; nothing ends the race. The camera cuts to the near chase view
(mode 0); a director then picks TV shots every 3–8 s (modes
11, 12, 5, 13; `game::TvCamera`).

The cut swaps `hud_race` for **`hud_race_complete`** (the HUD's window
chooser): a black veil (alpha 80) fading in over 0.5 s, `MSG` "WINNER"
(english.txt 81) for first place, else "RACE OVER" (82), and `POS` the
place as a digit + "st"/"nd"/"rd"/"th" (37–40) + " place" (41). A 5 s timer
(the race's end): the place fades out over its last 2 to 1 s
("WINNER" stays); at 0 it asks for **`hud_race_results`**: the finishers
in order, two columns of three rows, each the driver, the crew (english.txt
108 + crew; 108 is "Player's crew"), the car's display name and race time,
refilled as more cars finish; a row of a car still racing reads
"----------" for the driver and car and "--:--:--" for the time and,
oddly, the crew; rows past the field are hidden. (A crew race and a
network race fill their rows by their own code, with the same two strings
in other columns: open; Engstrom leaves those rows blank.) The respect
icon and counter are the career's (below).
Its menu is horizontal, `OptionCentered`: RETRY, REPLAY, CONTINUE, a quarter
of the width apart, the selected one (CONTINUE in a gameplay video) in the
middle in its HighFont, so RETRY sits half off the left edge. The UI map's
LEFT / RIGHT move along it and SELECT picks; each item's action is its
`AddItem`'s third word, handled by the HUD: `RESTART` (RETRY)
restarts the race (`restart_race`; a restart repairs the cars), `REPLAY`
plays it back (the `start_replay` window), `QUIT` (CONTINUE) leaves for the
front end. A career race has no RETRY, an online one no REPLAY either.

**Respect at the finish.** In a career race the player entered or drove
(not the intro's), `hud_race_complete` shows the estimate in `COUNTER` ("+n" green
0xff32ff32 above 0, else red 0xffff3232), and the best car's and the car
collection's respect (career.md, "Respect") each on its own line, only when
not 0: after 1.5 s `RESPMSG` "Best Car" (298) with its respect in
`RESPCOUNTER`, blinking (0.15 s of each 0.3 s) for 1 s, then the number
flies into `COUNTER` (3 a second of what is left, until within 0.5) with
"swoosh"; then "Car Collection" (297) the same; then `COUNTER` shows the
exact total and the lines go. A "CLICK" as the window opens when the
collection's line will come. The 5 s timer starts after the lines.
`hud_race_results` and `hud_cruise_results` show that total in their
`COUNTER`; a sprint has no `hud_race_complete`: `hud_sprint_results` shows
the estimate (its best car and collection are added as it closes, unseen).
Elsewhere (arcade, custom, watched or the intro's race) the icon and
counters are hidden. Engstrom plays the swoosh once a line (the game asks
for it every update of the flight: **Open** whether it restarts).

The port: `RaceSession` hands the player's car to its AI at the finish (the
viewer's `--autopilot` from the start), `viewer::RaceScreen` opens both
windows (the player's own name is in the save: blank), the chase camera snaps
to its near view, and the TV shots follow (cameras.md). The menu: RETRY
builds the race again from the grid (`RaceDriver::restart`, 4 s to the go,
no track intro: GUESS), REPLAY plays the race just driven back from its
start (the viewer records every race; when it reaches the finish the
results come up again), CONTINUE quits the viewer (no front end yet). Not
ported: the replay's own window (`hud_replay`) and cameras, the sound duck
at the finish.

## The replay

The results' REPLAY plays the race back from its start under
**`hud_replay`**. The game
records every car's state 4 times a second and interpolates; the port
replays the input it recorded, which gives the same race.

- **Screen**: letterbox bars, a progress bar (time / the recording's
  length), the state (PLAYING, FAST FORWARD, SLOW-MOTION, PAUSED; english.txt
  504–507), a row of icons (`AddTexturedItem`, their highlighted textures
  when selected) with the selected one's name under it (HIDE, CHANGE VIEW,
  RESTART, SLOW-MO, PLAY, PAUSE, FAST FORWARD, EXIT; 1649–1656), and the
  prompts NEXT CAR, ACCEPT, EXIT (the textures `ui_selectb_e`... in the
  language's copy). No lap, time or driver.
- **Controls** (the UI map): LEFT / RIGHT along the icons, SELECT the
  icon, SELECT2 (Page Down) the next car, BACK (Esc) exit. PLAY: normal
  speed; PAUSE: stops, again plays; SLOW-MO: a quarter speed; FAST FORWARD:
  0.25 s of race each frame (about 15 times at the game's 60 fps; the port keeps
  15 times at any frame rate), toggled, ended by moving along
  the icons; RESTART: from the start (no rewind in the game); CHANGE VIEW: TV
  shots → near chase → far chase → TV shots; HIDE: the panel goes until the
  next SELECT or BACK; EXIT: leaves the race (the game asks "Quit Replay?"
  first, then goes to the front end). Sound only at normal speed.
- **Cameras**: the TV director runs on (a new shot on the first frame);
  fast forward shows the near chase view; NEXT CAR follows the next car in
  the race's order and starts the director on it.
- **The end**: at the recording's end it starts again, looping.

The port: `play::ReplayScreen`, `RaceDriver::restart` with the race just
driven; in the game "Quit Replay?" and PLEASE WAIT as below ("The pause";
in the viewer EXIT quits). REPLAY opens behind the black PLEASE WAIT of
`start_replay`, RESTART and the end behind `restart_replay` (5 frames
each); the window's transitions play on each opening (the footer slides
in, the icons fade in after 0.5 s), finished by a key. NEXT CAR holds the
eye a frame looking at the new car (camera mode 8), then the cut
transition to a new TV shot (`game::TvCamera::hold`). The state text
(`RP_INFO`) has a transparent colour in the file (`Font goodtime11 0 236
236 1`): drawn as the file says, invisible (Open: whether the game sets
its colour).

Known problems (seen in the viewer): in the results menu's REPLAY of a
night circuit race (e.g. race 13), the TV shot at the start shows the
cars on the grid facing the camera with no headlight flares and no beam
on the road; the flares come on as the car nears the camera in the same
shot (2026-11-25). Ruled out: damage (no car's headlights break in the
race 13 replay), the beam angle (the cars face the camera), the camera
handed to the flares (the TV camera's own eye and FOV), and the 200 m
distance fade by placement alone (a car at rest puts the trackside
camera about 80 m ahead). Next step: log the followed car's light state
and each flare's reject reason at that moment. Also: the first TV shots
are often a car far away or none, perhaps the trackside camera's
placement (mode 11).

## The pause

**PAUSE** (DRIVER1: Escape, or the pad's button 9) opens **`hud_pause`** in
a race, from the track intro on, until the player's finish: not after it
(the WINNER and results windows ignore Escape) and not in a replay. It
takes the driving HUD's place (the game closes it), plays CLICK, and
freezes the race: the cars, the AI, the race clock and the countdown, the
weather, the replay recorder, the track zones; the cameras run with no
time passing, so the intro's flyby and the sweep stand still. The race's
streams and sound manager get pause calls (what is heard: open).

- **Window**: header and footer bars, PAUSED (caption 6), the menu
  CONTINUE, FRIENDS, PLAYERS, RESTART, OPTIONS, ABANDON RACE; offline the
  game **erases** FRIENDS and PLAYERS (and in an online race RESTART), so an
  arcade race shows **CONTINUE, RESTART, OPTIONS, ABANDON RACE** with
  CONTINUE selected each time it opens. Footer: SELECT "OK", no BACK hint.
  The PLAYER line (the pausing player's number) is hidden with one player;
  COUNTDOWN is empty offline.
- **CONTINUE or BACK (Escape)**: the race goes on, the driving HUD back.
  A resume during the track intro leaves the rest of the flyby clean, no
  driving HUD (seen in the game, 2026-12-17; the HUD chooser's skipped
  intro branch read as the opposite in the code).
- **RESTART**: a yes/no box, english.txt 85 / 1823 / 86 on three lines,
  "RESTART RACE?" / "ALL GAME PROGRESS WILL BE LOST." / "ARE YOU SURE?".
  YES: `restart_race`, a black screen with LOADING, for four updates;
  the race restarts in place (no reload): the cars on the grid, the
  intro as at the start (by race type: the challenges, circuits and
  point-to-points have it; a sprint from its first heat), then a 1 s fade
  from black. RESTART never judges the race.
- **OPTIONS**: `opts_ingame_bg` takes the pause's place with the in-race
  options list on it (`opts_ingame_menu`: AUDIO, GAME, GRAPHICS, STEERING
  WHEEL, VOICE, DONE; no CONTROLLER). AUDIO and GAME have their own race
  windows (`opts_ingame_audio`: no SOUNDTRACKS; `opts_ingame_game`: no
  AUTO-GEARS); GRAPHICS, STEERING WHEEL and VOICE are the front end's. The
  pages' rules are the front end's ([front-end.md](front-end.md#options)).
  DONE or BACK on the list return to the pause, still frozen, CONTINUE
  selected again. No save is asked for. The game opens its driving HUD
  again on a resume, so units and the driver aid info should show changed
  from then (follows from that; not checked in the game; the track map
  turned back on: open).
- **ABANDON RACE**: a yes/no box, english.txt 84 / 1823 / 86, "QUIT
  RACE?" / "ALL GAME PROGRESS WILL BE LOST." / "ARE YOU SURE?". YES:
  `closedown`, a black screen with PLEASE WAIT, for three updates; then the
  loading screen (the default art, `UI_ARCADE_LOADING`) and the race list.
  The race is not judged: arcade progress stays as it was, the race unticked
  and still selected, no autosave. (A "Win all races" cheat makes ABANDON
  count as a win: its code and how to reach the cheats screen are open.)
- **The boxes** start on NO; BACK does nothing in them; SELECT plays CLICK.
  Under a box the pause window shows only its frames.
- **Lap records**: after a YES to RESTART or ABANDON, a lap set before it
  that beats the route's record is stored and the high scores saved (no
  name entry).

**"Quit Replay?"** (english.txt 433): the replay's EXIT or BACK asks it
(unless the replay was saved), NO selected, over the stopped replay. NO:
the replay goes on; YES: PLEASE WAIT, the loading screen and the race list.
No judging there either: the race was judged at its live finish.

The port: `play::PauseMenu` (the windows, the boxes, the black screens and
the fade), run by `play::TrackSession` in the game (`Config::pauseMenu`;
the viewer keeps Escape to quit). Paused, the scene stands still too: the
track's animations and the effects (what the game does with them: open).
The race's sound is muted while paused (what the game does: open); the
AUDIO page's SFX sets its volume for after. OPTIONS runs the front end's
pages (`play::OptionsScreens`) on the player's options, and the race
takes the changes at once (`TrackSession::Config::options`); they last
through RESTART and RETRY and are written to the port's settings file as
a page is left. TRACK MAP turned on again mid-race shows what turning it
off hid (what the game does there: open). The lap-record check runs on
RESTART's and ABANDON's YES (`TrackSession::submitBestLap`). Every way
out of a race comes back through the loading screen with its own art
(`FrontEnd::raceEnded`); with the "Win all races" cheat (WIN.,
[front-end.md](front-end.md)) an abandoned arcade race counts as won.

Open (checks in the game): the rows and texts as above; the music and the
engines while paused, and whether the music resumes where it stopped; a
RESTART's LOADING and
fade; the loading art after ABANDON; a Show Off race passed and then
abandoned before its end (ticked?).

## Open

- The dial and meter smoothing (per frame, factors not found).
- The default HUD colour, the
  records file's header and per-entry last 4 bytes.
