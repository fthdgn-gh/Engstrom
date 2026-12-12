# Split screen (two players on one machine)

The console versions' two-player split screen is still in the PC game,
whole, but no PC menu leads to it: the main menu's MULTIPLAY goes straight
to the LAN game search, and the menu that offers SPLITSCREEN (`multi`)
opens only from inside the mode itself. Everything below is how the game's
code runs the mode; what is not proven is marked **Open**.

The mode is the game's mode 3 with two local players; the code tests the
one or the other, and they always go together.

## Setup

1. **`multi`** ("SPLITSCREEN: play a splitscreen game on one console",
   "SYSTEM LINK PLAY"). SPLITSCREEN can be chosen only with at least two
   input devices; otherwise it is greyed and the selection moves off it.
   (Open: which devices count, so whether one pad and the keyboard are
   enough.) Choosing it: two players, mode 3, race type RACE, then the
   car groups. BACK: the main menu.
2. **`instant_manu`** (the custom race's car groups): the group chosen is
   **both** players' group. It goes straight on to the route set-up (the
   one-player car screen is skipped); BACK goes back to `multi`.
3. **`instant_setup`** (the custom race's route wizard): district, route,
   laps (1-6; skipped on a point-to-point route), time of day, weather. With
   two players the opponents page never shows and the race has **no AI
   opponents**. BACK from the district page returns to the car groups.
   Offered: the routes the one-player custom race offers; no race type
   (always RACE), no opponents, no time limit.
4. **`split_selcar`** (`split_selcar.ui`): player 1 on the left half,
   player 2 on the right; each has a turntable, car name, logo, BHP, drive
   type, READY and LOCKED marks, and arrows.
   - Player 2 joins with **PRESS START** (the cover over the right half):
     the first input device not player 1's with any button down becomes
     player 2's (if several in the same frame, the last in the device
     list).
   - Each player, with their own device: LEFT / RIGHT the previous / next
     car of the shared group (a locked car shows LOCKED and cannot be made
     ready), UP / DOWN the colour, SELECT2 AUTO-MOD, SELECT3 CLEAR MODS,
     SELECT ready. All refused while ready.
   - BACK: un-ready; not ready, player 1 goes back to the route set-up,
     and player 2's device is let go (either player's BACK does that).
   - Each player's car, colour and mods are their own profile's car list
     (player 2's is a second profile object the game keeps, which nothing
     loads from a save: Open, what its name is).
   - Both ready: the race loads.

## The race

- **Two cars**, player 1 on the grid's first place, player 2 on the
  second; no AI. Race type RACE.
- A restart repairs the cars partly (as the career does), not fully.
- Each player's car follows their own AUTO-GEARS (player 2's is a second
  value in player 1's profile, below).
- A player who finishes is driven on by the AI and their half switches to
  the TV director cameras (the other half races on); the race goes on
  until **both** have finished.
- There is no race complete screen ("WINNER" / "RACE OVER") per player:
  once both have finished, the results table (`hud_race_results`) opens at
  the next camera cut, two rows, its TEAM column empty. Only player 1's
  input works it.
- A new best lap is saved under **player 1's** profile name, whoever set
  it.
- After the race the front end opens on `multi`.

## The screen

- **Two views, top and bottom, full width**: player 1's is the top half
  (0, 0)-(W, H/2), player 2's the bottom (0, H/2)-(W, H) of the screen.
  Each half shows the **same horizontal field of view** as one player's
  whole screen; the vertical one follows the half's own shape (half as
  tall).
- Each frame view 1 is updated and drawn after view 0, each drawing the
  whole scene with its own camera.
- **Off in split screen**: the glow and the exposure; the name tags; the
  intro's cut transitions; the skid smoke, the wheels' sand and spray and
  the wheel-spin effects (and so their sounds; the skid marks stay).
- The track's detail is halved: no mirrored track in the puddles, the
  light flares fade at half the distance, the track's level of detail
  lower (the detail scale 0.5 of [effects.md](effects.md) and
  [track.md](track.md)).
- Open: whether motion blur and depth of field run in split screen (nothing
  in their code tests the mode); whether the environment cube, the cars'
  projected shadows and the puddle mirror are made per view; whether every
  view draws every view's drops on the screen in the rain.
- A TV shot with a car right over the camera blacks out only that view's
  half.

## Cameras

Each player has their own camera, its mode (kept per player), CHANGE VIEW,
look back and pan from their own device. The chase camera sits higher and
further back in split screen ([cameras.md](cameras.md#chase-camera):
170/700, 200/830, 220/980 cm up/behind for modes 0-2) and pitches −0.10
(−0.12 with one player). The in-car view hides the player's own car from
their view only. Both views play the track intro together.

## HUD

- During the intro and the pre-start hold (player 1's camera), `blank_split`:
  only the black divider bar across the middle (y 0.496, 0.008 high).
- Racing, `hud_split`: the divider, and per player in their half: lap
  (LAP / LAPNUM / LAPS), position (POS / POSTH / POSNUM, of 2), race time,
  the rev dial with speed and gear, the gear light, the nitro meter (hidden
  without nitrous), WRONG WAY, a message line (each player has their own
  messages) and the countdown; the curve warning arrow (the driving aids,
  as player 1's option says, for both) at (0.445, 0.148) for player 1 and
  (0.445, 0.604) for player 2, 0.1 × 0.077.
- Not in `hud_split`: the track map, respect, the crew panel, the cars
  ahead / behind, the driving aids' text, split times, the units label,
  best lap and records, turbo. No "behind you" triangles and no race feed
  ("HAS FINISHED", new leader...).
- Speeds in player 1's UNITS for both.
- When a player finishes, their WINNER box (the caption "WINNER",
  whatever the place) comes over their half. (Open: its motion.)
- One countdown clock for both halves, switching on the same frame. (Open:
  whether each player's countdown shows in their own half, as the layout
  places it, or both in the top half.)

## Input and options

- Each player drives with the `DRIVER1` map on their own device (the
  controls files have only that map).
- Shared from player 1's profile: USE STEERING WHEEL, UNITS, DRIVER AIDS,
  and the gear change's rumble kick.
- The race reads player 2's own speed-dependent steering and steering
  sensitivity (`settings.dat` 0x229, 0x241), but no page sets them: only
  player 1's are on the STEERING WHEEL and GAME pages, so player 2's stay
  as the file has them (ticked, 0.5). Engstrom gives player 2 player 1's.
- Per player, **all kept in player 1's profile** (its `settings.dat`, a
  second value after player 1's: [saves.md](saves.md)): AUTO-GEARS, the
  camera mode, USE FORCE FEEDBACK and its strength. The PC options pages
  have no row for player 2's (the console ones had AUTO-GEARS and
  VIBRATION for player 2).

## Pause

- Either player pauses with their own PAUSE, until both have finished.
- The pause menu shows "Player 1" / "Player 2" (who paused) and takes both
  players' input. Player 2 paused: no RESTART (CONTINUE, OPTIONS, ABANDON
  RACE).
- CONTINUE gives both players their driving controls back; BACK, the one
  who pressed it.
- In-race OPTIONS: the GAME page opened by player 2 is player 2's (on PC,
  DONE only: its one row, VIBRATION, is hidden); player 2 pausing leaves
  out VOICE. The MAP row shows NO and cannot change with two players.

## Replay

A replay from the results stays split: one `hud_replay` over the two views
(the replay is chosen before the split HUD). CHANGE VIEW changes both
views' cameras, and the TV director, started in view 0, starts in view 1
too. (Which pads the game reads in it is Open; Engstrom: player 1's.)

## Sound

One listener per view: every sound is heard from the nearer of the two
cameras, in one mix. (Open: anything in music or speech that differs.)

## Open, in short

Which devices make SPLITSCREEN available; player 2's name; motion blur and
depth of field; render-to-texture passes per view; the rain drops per
view; the countdown's position for player 2; the WINNER box's motion;
music and speech.

## In Engstrom

How the port runs the mode (`game::RaceSession`'s seats, `play::RaceDriver`,
`play::TrackSession::drawSplit`, `game::RaceHud` with `splitSeat` and
`game::SeatWindow`); the viewer's `--split` races two players on arcade
race N.

- The open points, as the port settles them for now: no motion blur or
  depth of field in split screen; one environment cube and one set of
  projected shadows, from player 1's camera; each player's countdown in
  their own half (their `COUNTDOWN` element's middle); the WINNER box
  appears over the half at once; the pre-start sweep is player 1's in both
  halves.
- The game writes `MPH1` / `MPH2` but `hud_split` has no such element, so
  no units label shows (as in the game); speeds follow player 1's UNITS.
- Player 2's controls (the game has no way to change them): their own,
  the platform's preset by default (CLASSIC on a computer, NINTENDO SWITCH
  on the Switch 2, PLAYSTATION on the PS5, MODERN for the Vita's paired PS3
  pad: `config/defaults/<target>.toml`'s `[player-2]`), kept in player 1's profile (`engstrom.dat`'s
  `Controls2`; without a driver, settings.toml's `[player-2]` and
  `controls-2.toml`). Player 2's in-race OPTIONS list shows CONTROLS (only
  when player 2 paused); the page always edits player 2's, reads their
  pad alone and waits for presses on it alone (only the PAD column: the
  keyboard is not theirs). Its DONE applies them at
  once.
- The menus: MULTIPLAY opens `multi` (the PC game's goes to the LAN
  search); SPLITSCREEN is greyed until two devices are connected (the
  keyboard and a pad, or two pads; `input::splitScreenPossible`), the
  selection moving off it; SYSTEM LINK PLAY is not ported yet. On
  `split_selcar` player 2 joins with START on a pad (the second pad when
  there are two); player 1 keeps the keyboard and the other pads. Player
  2's BACK while not ready lets their pad go again, covering their half.
- The Switch 2: a pair of Joy-Cons off the console also offers SPLITSCREEN.
  Choosing it shows the system's controller screen for two players (each
  holds a Joy-Con sideways and presses SL + SR), or, where it cannot be
  shown, splits the pair itself (the right Joy-Con player 2's); BACK out
  of MULTIPLAY, and quitting, make them one controller again (the
  `platform::Window::arrangeControllers` pair;
  [docs/port/switch2.md](../port/switch2.md#controllers)).
- Player 2's AUTO-GEARS and USE FORCE FEEDBACK are read from and kept in
  player 1's profile (`settings.dat` 0x034, 0x221, 0x231; settings.toml's
  `[player-2]`); their USE FORCE FEEDBACK turns their pad's rumble on or
  off.
- Sound: each car, crash and track sound is placed for the nearer of the
  two views' cameras; the rain's fade with height follows player 1's.
- A restart repairs the cars fully: the game's partial repair differs only
  in keeping damage from before the race, which the port's custom-race
  cars never have (they are built new for the race).
- A TV shot's black (a car right over the camera) covers that view's half
  alone.
- The results open as soon as both players are in, not at the next camera
  cut; the NAME column stays empty (player 2's name is open).
- Three or four players are not the game's and are not offered.

