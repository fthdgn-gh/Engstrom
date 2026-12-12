# The front end: windows, menus and the flow between them

How the game runs its menus: which windows it opens, how one leads to the
next, how menus react to input, and how windows come and go. The window
files themselves (`.ui`, captions, fonts) are in
[ui-windows.md](ui-windows.md); the port's design is in
[../port/frontend.md](../port/frontend.md).

Sources: the game's code, its data files, and two video captures of
Juiced 1.1 on PC (a boot left alone, and a boot through the options and an
arcade race and back). Points not settled are listed at the end.

## Window managers

The front end, the race HUD and the loading screens each keep their own set
of open windows. Within one:

- **A stack of windows.** Every window in it is drawn every frame, bottom
  to top; only the top one is updated (input, its menus, its timers).
  Windows below keep their 3D views turning and nothing else.
- **An overlay**: one window above the stack, updated with it (the loading
  screens use it).
- **Message boxes** (`msgbox`, `msgbox_critical`, `msgbox_network`): above
  everything, see below.

A window is built once, the first time it opens, and reused afterwards;
reopening it restarts its entrance transitions.

### Moves

A window asks for a move; the move happens at the start of the next frame,
and only the first move asked for in a frame counts.

| Move | Effect |
|---|---|
| switch to *w* | close every window (and the overlay), open *w*; nothing happens if *w* is already the bottom window. Takes one extra frame. Nearly every menu choice in the front end is this move |
| switch after exit | as above, once every element of the top window has finished its exit transition (the main menu leaving) |
| open on top | open *w* above the others |
| close | close the top window; the one below shows as it was, without reopening |
| replace | close, then open *w* |
| overlay | open *w* as the overlay |

When a window closes, the selection of its menus is kept, and restored when
it opens again: the main menu reopens on the row last used.

### Each frame

1. The frame time, capped at 0.1 s.
2. The pending move.
3. Update: a critical or network box alone if one is open; else the message
   box, then (unless the box is modal) the top window: its input, every
   element (transitions, menus), button focus, then the window's own logic.
   Then the overlay.
4. Draw: the stack bottom to top, the top window's extra drawing, the
   overlay, the message box. While a message box is open the windows behind
   draw only their elements whose name contains `FRAME_` (backgrounds,
   bars, the movie), so the page behind is reduced to its frame.
5. A black fade over everything when one is running: it starts at full and
   clears in 1 s (the game starts one entering a race).
6. The critical and network boxes, above the fade.

A window's elements draw in the file's order. Each is a quad whose corners
go top left, top right, bottom left, bottom right, so its two triangles
meet on the top right to bottom left diagonal. A `VertexColour` per corner
(A R G B) is interpolated across the quad and multiplies the texture: the
black-to-clear shade behind a menu (`MENUBG`) is one smooth quad.
`Additive` boxes and `ADDITIVE` menu items add their colour to what is
below: a menu's bar over the white line beside it leaves the line white,
and over the movie it brightens with it (the 2005 recordings).

## Input

The front end reads the controls file's `UI` action map. Each frame it
makes one input code:

| Actions | Code |
|---|---|
| UP, DOWN, LEFT, RIGHT | the direction |
| SELECT, START | select |
| SELECT2 .. SELECT7 | the window's extra buttons (e.g. SELECT2 = PgDn "next car", "audition track") |
| BACK, BACK2 | back |
| SCROLL_UP/DOWN/LEFT/RIGHT | a separate scroll code (no repeat; menus ignore it) |
| AXIS1_X/Y, AXIS2_X/Y | analogue values (turning a car model) |

**Repeat.** Directions repeat while held: the first of LEFT, RIGHT, UP,
DOWN held gives its code, then nothing for 0.25 s if it is a new direction
or 0.075 s if it is the same one as before; letting go of all four resets.
So a held DOWN steps once, waits a quarter second, then steps about 13
times a second (the user's check: the bar keeps stepping).

A button pressed in the same frame as a direction wins.

**Skipping transitions.** Any input code while the window's transitions
are still running completes them all at once, and the code is still acted
on: pressing Enter while the main menu's rows slide in opens the selected
entry straight away.

## Menus

A `Menu` element's items come from `AddItem caption value action help`:
the caption line, a number the window's code can find the item by, the
action word the window's code acts on, and the caption line of a help text
(or -1). `AddTexturedItem` takes two textures first.

- **Direction**: `MenuType VERTICAL` (the default) moves with UP and DOWN,
  `HORIZONTAL` with LEFT and RIGHT. Neither wraps: at the first or last item
  nothing happens (the user's check).
- **Disabled items** are drawn in RGB(41, 69, 82); vertical menus skip them,
  horizontal ones do not.
- **Select and back** are not the menu's: the window's own logic takes the
  selected item's action word when select (or back) comes, and plays
  `CLICK`.
- **A move** plays `SELECT` and refreshes the help text.
- **Every menu of the top window** takes the input, each moving its own
  selection. Windows that pair a text list (`MENU`) with a list of bars
  (`BACKMENU`: the main menu, the options menu, the profile manager, the
  race-type choice and a few more) set the bars' selection to the list's
  after every step, without easing: **the main menu's orange bar jumps**
  from row to row (the video shows it on one row in one frame and on the
  next in the following one).
- **The highlight position** eases toward the selection, `pos += (selected
  - pos) x dt x 10`; it shrinks a textured item while it catches up (below)
  and scrolls a long list.
- **Slide-in**: each time the window opens, `reveal` grows by 8 x dt up to
  the item count; row i is drawn `(1 - (reveal - i)) x widest` to the left
  while `reveal - i < 1`. One `SWOOSH` per row, the first when `reveal`
  reaches 1, only for rows with a caption (lists of bars never swoosh).
- **The selected caption dims**: its alpha is `clamp(|c| + 0.25, 0.25, 1)`
  with `c` going from 1 down at 3 a second and set back to 1 when it passes
  -1 (each frame, frame time capped at 0.1 s): a dip to 25 % and back about
  every two thirds of a second. Changing the selection does not restart it.

### How a menu is drawn

W and H are the screen's size in pixels; the element's box is ex, ey, ew,
eh (fractions of the screen); IH is `ItemHeight`.

- **x**, by `Align` (the default is centred): left `ex W + 10`; right
  `(ex + ew) W - 10 - width - count x TextXOffset`; centred on the box.
- **Vertical, not centred**: row pitch `p = IH H + 3`; row i's centre is
  `ey H - top p + (i + 0.5) p` (top = the first row shown). A list keeps
  `max(1, trunc(eh H / p - 1))` rows below its top row: moving past them
  scrolls, and while it scrolls the rows move with the eased position.
- **Vertical, `OptionCentered`**: step `IH H + 2`, row at the box centre
  `+ (i - pos) step`; the other rows shift by `UnselectedOffset` in x and by
  `HighlightItemHeight H + 2` away from the selected row.
- **Horizontal, `OptionCentered`**: step `IH W + 10` (or 1.2 x the widest
  caption when that is wider than `IH W`), item at the box centre `+ (i -
  pos) step`; the other items shift down by `UnselectedOffset`.
- **Horizontal, not centred**: items `IH W + 3` apart, the row centred.
- **Text**: the row's centre plus 0.3 of the font's line height is the
  baseline; positions are truncated to whole pixels. The selected row uses
  `HighFont` and its colour (a menu without one draws no caption on its
  selected row), the others `Font`; disabled rows RGB(41, 69, 82). The
  widest caption (for the slide-in) is its width + 20 pixels.
- **Textured items** (`AddTexturedItem unselected selected ...`): an empty
  name draws nothing in that state. The quad is the box's width and IH H
  high round the row's centre (vertical), or IH W wide and the box's height
  (horizontal). The selected item is drawn at its own row, inset on each
  side by 0.15 x |selected - pos| of its size (full size once the position
  has arrived); the others are inset 15 %, shifted by `(1 - |selected - pos|)
  x UnselectedOffset`, at most half alpha. `ADDITIVE` is per item. In Czech,
  Polish and Russian a `ui_pan5_` bar is drawn 4 pixels higher (not in the
  profile manager).
- **ClipMenu** clips a vertical menu to the box's height (the whole width,
  so rows can slide in from the left) and a horizontal one to the box.
- **AutoArrows** (horizontal menus): `ui_arrow_left` and `ui_arrow_right`,
  12 x 24 pixels, additive, animated from a 4 x 2 sheet at 12 frames a
  second, either side of the box centre at a spread easing toward (the
  selected caption's width + 15) / 2 + 25; no left arrow on the first item,
  no right arrow on the last. (The port scales the 24, 15 and 25 as the
  caption is drawn past the game's 800 font files, the game's own below.)
- **HelpText** puts a ticker at its own rectangle (screen fractions) showing
  the selected item's help line, started again at each move and when the
  window opens ([ui-windows.md](ui-windows.md#tickers)); the options menu's
  sits below the screen.

**Buttons** (`Button` elements) move focus by the names in their
`UpButton`/`DownButton`/`LeftButton`/`RightButton` (wrap only if the data
names it), playing `SELECT`; `HighlightButton` sets the first focus.

**Sounds** play from the front end's sound bank at most once every 0.05 s
each: `SELECT` (a move), `SWOOSH` (a row sliding in), `CLICK` (a choice),
`NO` (something not allowed, e.g. a locked series), `WARNING`.

## Transitions

`Transition effect duration delay [LOOP]` (seconds). The delay runs first;
during it the element sits at the effect's start (off screen, or
invisible). Progress p goes from 0 to 1 over the duration:

| Effect | Coming in | Going out |
|---|---|---|
| `SLIDE_LR` | x offset -(1-p) x screen width | -p x screen width |
| `SLIDE_RL` | +(1-p) x screen width | +p x screen width |
| `SLIDE_TB` | y offset -(1-p) x screen height | -p x screen height |
| `SLIDE_BT` | +(1-p) x screen height | +p x screen height |
| `FADEIN` (and any unknown word) | alpha p | alpha 1-p |
| `GROW` | size p about the centre (drawn shrunk by (1-size)^2), alpha p | size 1-p |
| `FALSH` | a white flash over the box fading out | fading in |
| `GROW_HORI`, `GROW_VERT`, `GROW_UP`, `GROW_DOWN`, `GROW_LEFT`, `GROW_RIGHT`, the diagonal slides | nothing: the element shows at once once its delay is over | |

A transition advances only while its element is drawn. `LOOP` restarts it.
Every window plays its entrance transitions each time it opens. Exit
transitions play only where the window's logic asks for them (the main
menu as it leaves); otherwise a window is cut away at once. The videos
agree: the profile manager's highlight row slides in from the left while
its `GROW_UP` line is whole from the first frame.

## Message boxes

A box shows a text and a choice: OK, YES/NO in brackets, or none (a
"please wait"); some are modal (the windows behind stop updating). In a
YES/NO box the answer is whether the selected item's action word is `yes`;
the first selection is NO; back does nothing. Boxes seen: "Load
Successful", "Quit Replay?", "Quit to Windows / ARE YOU SURE?", the warning
about losing unsaved progress (back on the main menu).

## The boot (PC)

| Window | Shows | Ends |
|---|---|---|
| `startup` | "Loading... Please Wait" | while the game loads (about 3 s of black in the video) |
| `disclaimer` | WARNING and three lines; the Juice Games and THQ logos | 3.0 s on screen (the game's 5 s timer starts while it is still loading); cannot be skipped |
| `legals` | the copyright and trademark lines, Bink's logo | 9 s (a 0.8 s cross-fade in from the warning); cannot be skipped |
| `splash` | movie `THQ` | its end, or 0.4 s after a key |
| `juicesplash` | movie `juicegames` (the Juice Games logo, then Intel's "Runs great on Pentium 4") | its end, or a key (a key still held from the THQ movie skips it at once) |
| `skippable` | movie `JuicedCGI_PC`, the intro (99.7 s) | its end, or a fresh key press; the menu music starts as it closes |
| `start` | the looping `hub_01` movie, "PRESS ENTER" (the `PRESS` text has no caption of its own: the code sets english.txt line 24; it fades in after 0.75 s over 0.75 s and then stays, steady) | any key (`CLICK`) opens the profile manager; 100 s idle plays an attract demo (`attracts\attract1`, then `attract2`, alternating) |
| `driver` | PROFILE MANAGER: CREATE NEW DRIVER and the profiles | a profile chosen and loaded ("Load Successful") opens the main menu; CREATE NEW DRIVER the name entry (`keyboard`, up to 10 profiles); back returns to `start` |

The front-end music is `audio\ui\music1`, a 9.7 s loop (the video's music
repeats every 9.66 s).

### The profile manager (`driver`)

Title "Profile Manager" (english.txt 2017, not the window's own LOAD
PROFILE), the list CREATE NEW DRIVER then the profiles of the game's save
folder ([saves.md](saves.md)), the bar DELETE (SELECT3) / OK / BACK.
SELECT on a profile loads it and shows "Load Successful" (jettext's PC
block), then the main menu; a profile that cannot be read shows "Load
failed! Save game is corrupt". BACK returns to `start`. **Open:** the
order of the list (the folders' order on disk?), the title's blinking.

**CREATE NEW DRIVER** (with 10 drivers already: "There are too many
drivers! Please delete an existing driver.", english.txt 1625) goes
through four screens, then the save:

| Step | Window | What | BACK |
|---|---|---|---|
| 1 | `keyboard` | NEW DRIVER NAME (472), starting from "Player" (167) | the list |
| 2 | `cmschooselogo` | CREW LOGO: 19 logos (the window's 20 but `ui_chooselogo_19`) | the name again, as entered |
| 3 | `cmsmobilechoose` | CHOOSE PHONE: MOTOROLA V980, V525, SHARP 902, GX30, SONY ERICSSON V800, K700I | the logo |
| 4 | `keyboard` | NEW CREW NAME (473), starting from "MyCrew" (169) | the phone |
| 5 | `saveprofile` | "Please wait...", then "Save Successful" and the main menu | none |

The keyboard: names of 1 to 15 characters, letters and digits (the crew's
name a space too); a key not allowed plays NO, DONE on an empty name only
NO. The first key replaces the starting text; the PC's backspace there
wipes all of it, the on-screen BKSPC one letter. DONE refuses a name that
holds a word of `profanities.txt` and none of `nonprofanities.txt` (the
name in lower case, letters and digits only): "Illegal name." (1738). A
driver of the same name: "Driver already exists. Overwrite previous
Driver?"; NO goes back to the name. The new profile is the one in use
afterwards, with every option at its default and the arcade fresh.

**Case**: the keys open in lower case. The on-screen SHIFT is for the next
key only (any key press ends it, typed or not); CAPS (SELECT2: PgDn, or
the pad's) is a lock, which with a SHIFT pending only cancels the SHIFT.
The PC's Shift flips the case while held, and pressing it cancels the
on-screen SHIFT; Caps Lock does nothing. A key types its caption in the
case shown (CAPS against SHIFT); a PC letter comes in that case too. The
letter captions switch case, but the keys' font (GOODTIME14_OUTLINE) draws
a lower-case letter as its capital, so the case shows only in the name.
No capital is added by itself.

**Look**: every key's letter blue (0, 180, 255), the focused key's yellow
(236, 236, 1) pulsing (ui-windows.md, "The highlight's ghosts") over its
box turned grey (64, 64, 64; the others black), both at alpha 175/255 for
the box. A key the name may not hold (SPACE for a driver; `-`, `@`, `.`
for both) and DONE while the name is empty are dark red (128, 0, 0, alpha
200). BLANK1..5 are drawn keys that type nothing. SYMBOLS (a page of
``" # $ % & ' ( ) * + / : ; < = > ? [ ] ^ _ ` { | } ~`` on the letter keys)
is the online windows' only: its prompt is hidden here.

**Open:** what the game counts as the same name (case), how the phone's
picture follows its name, which key has the focus as the keyboard opens.

**DELETE** (on a profile): "Are you sure you want to delete driver
<name>?" (jettext), "Deleting...", then "Delete successful!" (english.txt
1496) or "Could not delete driver."; the list is built again. The
profile's folder goes, files and all.

The port's profile manager lists the profiles (Engstrom's and the game's,
sorted by folder), opens on the one last chosen (`[game] profile` in
settings.toml, else the first), loads its arcade progress and remembers
the choice. CREATE NEW DRIVER and DELETE are as above
(`engstrom::ProfileScreens`), written to the port's own folders only
([saves.md](saves.md#the-port)): the keyboard takes the PC's keys too
(letters, digits, space, backspace), as above. The overwrite
question comes for a name already listed, in any case; YES makes the
port's profile of that name, which a game's profile of the name then
stays behind. The port's options are its own (`settings.toml`), not the
profile's, so a new profile leaves them as they are.

## Extras (`extras`)

The main menu's EXTRAS: SHOWOFF TUTORIAL VIDEOS, SAVE, HI-SCORES, CREDITS,
CHEATS, DONE (the window's REPLAYS row, with one of its bars, is taken away
by the code each time it opens). VIDEOS opens the tutorials
([movies.md](movies.md#the-show-off-tutorials)), which come back here;
DONE and BACK return to the main menu. Nothing on PC reaches the window's
other movie lists (`videos`, `vid_extras`) or the replay loader.

- **SAVE** saves the profile, asking "Are you sure you want to save?"
  (english.txt 1504), or, with autosave off, "Do you want to enable Autosave
  and save your driver?" (1503) and the row reads ENABLE AUTOSAVE (1550).
  YES opens `autosave` on top with "SAVING..." (1611; autosave switched
  on if it was off) while the save runs. **Open:** the game's save job
  in that window (its boxes, how long it stays). The port's autosave is
  always on (it saves after each race), so the row stays SAVE; YES shows
  "SAVING..." for a second (the port's choice), writes the profile in use
  (its own copy, [saves.md](saves.md#the-port)) and goes back, or shows
  "Save failed! Data write error" with no profile in use.
- **HI-SCORES** (`viewhiscores`): a district at the bottom (english.txt
  576–584; LEFT / RIGHT, no wrap; it opens on the first), and that
  district's twelve routes in the route table's order, with or without a
  record: ROUTE (586–593 "Route 1".."Route 4 (R)", 599 Showoff, 600
  Sprint, 601 Point-to-point, 1972 its reverse), PLAYER (the holder, "..."
  where it does not fit), TIME/SCORE (a lap time as the HUD writes it,
  `--:--:--` for none; Show Off's score with thousands separators), CAR
  (english.txt 211 + the car's place in the car table, `-` for none). UP /
  DOWN move the four columns together; the row stays as the district
  changes. **Open:** the ROUTE header sits mostly off the screen in the
  data.
- **CREDITS**: four pages (english.txt 780–873, 874–1099, 1100–1310,
  1311–1484), one line each, rising from the bottom of the text box at 30
  pixels a second and starting again once all has gone past the top (the
  text's `Autoscroll`); MORE the next page, round; BACK the extras.
- **CHEATS** (`CMSCheats`): four letters, A–Z and `.` with UP / DOWN,
  LEFT / RIGHT between them (round), the focused one between its arrows;
  ACCEPT checks them: a code plays WARNING and says its line, then the
  extras; anything else "Invalid Cheat Code." (1507). The game's table
  has eight codes, but it ships with seven disabled: their first letter
  replaced by "1", which the letters cannot show (tools such as
  JuicedEditor put the letters back). Only PINT can be typed as shipped.
  By their original codes:

  | Code | Shipped | What it does | Line |
  |---|---|---|---|
  | PINT | PINT | every arcade race, car and route unlocked, both special series open | 395 "Arcade / Custom mode Unlocked" |
  | DOSH | 1OSH | the career's money 10,000,000 | 396 "You have more cash" |
  | RESP | 1ESP | each rival crew: two races placed counted, respect 2000, the HOST right, its leader a phone contact "<short name> (<crew>)"; then every rival's respect applied (its rights granted) and the award and respect queues emptied | 397 "Everyone now respects you" |
  | CARS | 1ARS | each of the 53 cars: a race placed counted, its unlock steps given (100), every performance, styling and paint level to 10, then every performance level to 3 (Prototype); then one new car of each model 1..52, owned or not, a palette colour each, until the garage holds 55 | 398 "You now have all the cars" |
  | CREW | 1REW | every crew mate not yet in the crew joins | 399 "You now have a full crew" |
  | CHAR | 1HAR | character test mode: a developer clip browser in the grid walk | 400 "Character test mode active" |
  | WIN. | 1IN. | every arcade race judged is won, and ABANDON wins it, until the game is closed; the career's results no longer set VIEW WINNING CAR's car (it shows the last one set, or none) | 401 "Win all races active" |
  | ALL. | 1LL. | PINT, DOSH, RESP, CARS and CREW, then the rivals' skill offset at its highest (0) | 402 "All cheats applied" |

  A "race placed" adds 1 to the player's judged races and every crew's
  pink-slip counter.

The port: `engstrom::ExtrasScreens`, the codes in `config/cheats.toml` by
their original names (CHAR left out: the port has no clip browser); the
career ones (`game::career::cheatMoney` and the rest) change the profile's
saved career, none when it has none; WIN. wins every arcade race, and in
the career's results stops VIEW WINNING CAR pointing at the winner (the
game then shows the car last shown that way, if any; the port hides the
button); the high
scores from its own copy of the records file, else the game's; PINT's
unlock is saved with the arcade progress ([saves.md](saves.md));
`UiScreen::setMenuFit` cuts the PLAYER column's names.

Engstrom adds a code of its own, SHOP (`game::career::cheatShowroom`):
DOSH's money and CARS's unlocks (every car's upgrades and styling), with
every model in the dealer's showroom (the judged races raised to the
highest tier's 3 × tier, nothing else counted, so no pink-slip calls) and
the stock drawn again at once; no cars are given. A cheat of the port's
own says its `text` from `cheats.toml` (by language, English for the
others) where the game's codes say their line.

## The main menu (`menu`)

Eight items over the looping `hub_01` movie: CAREER (`CMSHub`), ARCADE
(`instant`), CUSTOM RACE (`custom`), MULTIPLAY (`multi`), ONLINE
(`online`), OPTIONS (`options`), EXTRAS (`extras`, below), QUIT (`quit`). Each
choice plays `CLICK` and switches to: career, the arcade's series list
(`arcade_championship`), the custom race (`instant_manu`), the LAN search,
online, the options (`opts_bg`), the extras. QUIT asks "Quit to Windows /
ARE YOU SURE?"; YES closes the game at once. Back asks about losing
unsaved progress; YES returns to the title screen, NO stays. The first
time the menu opens it also loads the high scores.

## Options

OPTIONS (from the main menu, and from the pause menu) lists AUDIO, GAME,
CONTROLS (front end only), GRAPHICS, STEERING WHEEL, VOICE, DONE. The
pages, with the game's defaults:

| Page | Settings (default) |
|---|---|
| AUDIO | MUSIC (0.9), SFX (0.75), SPEECH (1.0), sliders; SOUNDTRACKS (front end: the songs to play) |
| GAME | AUTO-GEARS (yes; not in a race), TRACK MAP (yes), UNITS (MPH for English, KPH otherwise), DRIVER AID INFO (yes), A.I. DIFFICULTY (normal / hard), STEERING SENSITIVITY (0.5, slider) |
| GRAPHICS | BRIGHTNESS (0.5, slider, the gamma ramp), TRACK DETAIL (slider), SHADOWS, REFLECTIONS (off / low / medium / high), MOTION BLUR, LIGHT FLARES, DEPTH OF FIELD, RESET TO DEFAULTS |
| STEERING WHEEL | USE STEERING WHEEL (no), USE SPEED DEPENDENT STEERING (yes), USE FORCE FEEDBACK (yes), FORCE FEEDBACK STRENGTH (0.5), STEERING SENSITIVITY (the GAME page's) |
| VOICE | input and output devices (none) |

The rows are buttons (focus moves by their neighbour names); the sliders
are meters moved continuously while a direction is held, half the range a
second, no steps. Toggles flip on LEFT or RIGHT (REFLECTIONS steps and
wraps). AUDIO and GRAPHICS change at once; BACK reverts them (GAME reverts
all but the difficulty; STEERING WHEEL and VOICE only change on DONE).
The graphics defaults come from a table by the graphics card (the port
starts from medium reflections, the others on, detail 0.75).
Leaving OPTIONS in the front end (DONE or BACK) with the profile's autosave
on, the game opens `autosave` on top ("AUTOSAVING...", its own caption, on a
dark box; no progress bar) while it saves the profile, then goes back to the
main menu: in a capture it stayed 6 frames at 30 fps. Leaving them in a race
goes back to the pause menu without it.

The port keeps the options in its own `settings.toml` (the settings
folder: `%APPDATA%\Engstrom` on Windows). The first time, it starts from
its defaults, then the platform's own (`config/defaults/<target>.toml`,
the settings file's form: the PS5's sets every graphics option to its
highest and the full screen), then the game's graphics from its
`reg.cf1` where there is one ([startup.md](startup.md));
`game::Options`. A settings file is read over the platform's defaults, so
an option an older file lacks (one added since) takes the platform's
value. Applied so far: the front end's music and UI sound
volumes, the race's sound (SFX), units, track map, driver aid info,
motion blur, reflections, steering sensitivity, and LIGHT FLARES gating
the exposure. Stored, not applied yet: speech, auto gears, the
difficulty, brightness, track detail, shadows, depth of field, the wheel
and voice settings. The game resets the options to defaults each time the
title screen opens (a profile then brings its own); the port keeps its
own file (on its first run started from the profile's, [saves.md](saves.md)).

The port's pages (`play::OptionsScreens`; in the front end the windows in
config/frontend.toml, in a race `play::PauseMenu`): OPTIONS from the main
menu and from the pause menu ([race-hud.md](race-hud.md#the-pause)),
AUDIO, GAME, GRAPHICS, STEERING WHEEL and VOICE with the rules above; the
file is written as a page is left; CONTROLS is the port's own mapping
page ([port/frontend.md](../port/frontend.md#control-mapping-a-screen-of-our-own)).
Leaving OPTIONS with a profile in use shows AUTOSAVING... for 0.2 s, as the
capture (the settings themselves were written as each page was left).
SOUNDTRACKS is its own page (`play::SoundtrackScreen`: ticks and the
audition; leaving makes a new playlist). Not yet: voice devices (None),
the pages' help ticker.

## Loading tips

A race loads behind a loading window and its spinner, by the game mode:
arcade `arcade_loading` + `arcade_loader_anim`, custom race `custom_loader`
+ `custom_loader_anim`, career (and the career's test drive) `loader` +
`loader_anim`. The three windows share one handler, which puts a tip in
`TIP_MSG` (the files hold a "!Blah" placeholder there), by the race's type:

| Type | english.txt line |
|---|---|
| Sprint | 73 (manual gears only) |
| Perfect lap | 74 |
| Speed | 75 |
| Timed lap | 76 |
| Show Off | one of 77, 1878, 1879 (`rand() % 3`) |
| others (circuit, point-to-point) | career, team race: 1822 (how a team wins) when `rand() & 1`; else career: its own tips 1862–1877 when `rand() & 1`; else the general tips 1849–1861 |

Two counters, shared by every loading screen, move on each one, before the
type is looked at: the career's (the first `rand() & 15`, then +1 round 16),
then the general one (the first `rand() % 13`, then +1 round 13). A team
race is one with more than one driver per crew; the game's test also leaves
out race mode 9. The port: `game::LoadingTips`.

## LAN

The LAN game's windows (the session itself: network.md). MULTIPLAY starts
the network (no network: box 513) and opens `link_search` with one local
player. The `multi` window, reached only after a split-screen race, names
its link row LAN MODE (1661) and goes to the same place. Engstrom's
MULTIPLAY opens `multi` (the split-screen decision), LAN MODE then the game
list.

- **`link_search`**: GAMELIST, rebuilt every second while not joining: NEW
  GAME (1647), then each game found as `<name> (<players>/<most>)`; the
  highlight stays on its game by address. NEW GAME hosts under the profile's
  name (16 characters for the player, 31 for the game), at most 6 players,
  then `link_lobby`. A game joins behind JOINING GAME... (680, no buttons);
  the host's answer closes it and opens `link_lobby`; a refusal says "This
  game session is full" (1635), no answer "The connection to the host has
  failed." (1645), and the list stays with the search restarted. BACK lets
  the network go.
- **`link_lobby`**: six slots in lobby-points order (most first): the
  name, POINTS and RACES; the CPU icon for a machine's second player; the
  player icon for the host machine's player, by the game's test of the
  unsorted list's player at the slot's place (so after a sort that moves
  players it can mark another slot; Engstrom keeps the test). CLIENTTEXT is
  hidden on both sides, the friends, players and ratings off line; a client
  has no SELECT. The host's SELECT: stage 1, `instant_manu`, with any number
  of players.
- **The set-up**: the custom race's `instant_manu` and `instant_setup`,
  shared. Locked cars are not greyed. The host's highlighted group goes out
  (0x08) as it changes and on SELECT (no `instant_selcar` or race type: on
  to `instant_setup`). The setup opening sends 3 laps, a 3-minute limit, a
  time of day of 1..3 at random (never night) and dry; each page sets its
  stage as it fills and sends its value as the highlight changes; the
  pages: district, route, laps (not for a point-to-point), time of day,
  weather; then no opponents, stage 8 and `link_selcar`. A client's title
  reads "please wait..." (1551), its OK hidden; it shows the host's page and
  value with its keys off. (**Open:** whether every district and route is
  offered on the network; Engstrom offers them all.)
- **`link_selcar`**: six slots in the session's player order: the name,
  READY or the cross, the car; LOCATION, ROUTE (POINT-TO-POINT, or the route's
  number, then Reversed) and LAPS ("-" for a point-to-point, whose laps the
  host sets to 1). The player's car is the group's car the car screen last
  showed, sent as the window opens. SELECT turns ready on and off; CHANGE CAR
  (while not ready) opens `instant_selcar`, whose SELECT comes back (the car
  sent again) and whose BACK asks "Back out? / ARE YOU SURE?" (422, 86),
  YES keeping the car before. COUNTDOWN shows the launch count under 15 s
  ("1" in its last second). The launch: the loading screen on every machine.
- **BACK** in a session window asks, starting on NO: the host in the lobby
  1598, the host past it 1536, a client 1537. YES: the host past the lobby
  takes everyone back to it (stage 0); otherwise the machine leaves for
  `link_search`. At the car choice BACK also takes the ready back.
- **After the race**: the lobby while the session lasts, else the game
  list. The host gone during the race: a box with CONTINUE over the race,
  "Host has left the game" (49), or over `hud_pause` "The connection to the
  host has failed." (1645) when it went silent; CONTINUE closes the race down
  and the game list follows. (The game's box is `msgbox_network`; Engstrom's
  is `msgbox`, and its race stands still under the box in both cases.)

The race shows "NEW LEADER" (1633) or "1st" with the name, "Race ends in n
seconds" (1616, 1617), and a watcher's "Spectator ... has joined / has left"
(55, 52, 51).

A machine that joins during a race watches it: no car of its own, no
countdown, `hud_spectator` in place of the race HUD (NEXT CAR with
`ui_selecta`, hidden with fewer than two racers), the followed car's name at
the bottom centre (x half across, y 0.84 down). It follows the first racer;
SELECT takes the next one round the session's table that races and has not
left, and a followed car whose player leaves is swapped at once. It never
finishes; it leaves with everyone when the host goes back to the lobby.
(**Open:** the game's CHANGE_CAMERA cycle for a watcher (its views 0, 1, 5)
is Engstrom's usual one; with nobody left the game turns to a TV camera,
Engstrom stays on the last car; whether the watcher sees the race's notices,
which Engstrom shows on the race HUD it does not have.)

**Labels.** In a LAN race the cars' labels take the place of the name tags
and the "!" marks: every other machine's car that has not left, and this
machine's own once it has finished; the player's name cut to 15
characters, with " (PAUSED)" (53) while that machine is paused. goodtime11,
opaque yellow (`0xFFFFFF00`, read as ARGB as the "!" marks are; **Open:**
the byte order), 120 cm over the car, the text's baseline there and centred
across it, fading out by 100 m of depth. They show for 2 s after a crew
order key (the four DRIVER_TACTICS; the third row is off in a LAN race),
and always for a watcher, whose followed car's label is moved to the view's
bottom centre. In stages 10 and 11 "Waiting for players..." (54) is drawn in
the same font and colour at the view's middle.
In a LAN race `hud_pause` has no RESTART; a client's ABANDON RACE reads
"Leave Session" (2008) and asks "Leave game session? / ARE YOU SURE?" (1537,
86), the host's asks as offline (84, 1823, 86). `hud_race_results` has no
RETRY or REPLAY: one row, the host's "End Race" (2007), a client's "Leave
Session" (2008), selected; it asks the host "End Race / ARE YOU SURE?" (2007,
86), a client 1537, 86, NO first; BACK does nothing. YES, in either: the host
takes everyone back to the lobby (stage 0), a client leaves the session for
`link_search`. A pause stops only that machine's race; its car goes on being
sent, marked paused.

Sending failing for 3 s (seen two frames running): "A network error has
occurred." (1678) with CONTINUE, over `hud_pause` while the player's race is
not finished; CONTINUE leaves the session (host or client), closes the
network and goes back to the main menu (`menu`). (The game also gives a
host whose network comes back a 9 s way out; whether that can happen on a
LAN is open, Engstrom has none. Engstrom's box is `msgbox`, modal.)

The port: `engstrom::LanScreens`, `play::LanRace`.

## Online

The protocols: [online.md](online.md). GameSpy's servers are gone; Engstrom
speaks the same protocols to the servers of a domain the player chooses
(LOGON's SERVER row, Engstrom's: `[online] domain` in the settings), so any
server that speaks them (such as a self-hosted OpenSpy) works, with copies of
the original pointed at it too.

**The login comes first.** ONLINE on the main menu opens `online_main` when
logged in, else `online_logon_gs` (CONNECT, CREATE PROFILE; the EULA row is
hidden). The forms (`online_connect_gs`: NICKNAME, EMAIL, PASSWORD, SUBMIT;
`online_create_gs`: those and VERIFY PASSWORD) open with no row focused;
after the keyboard the next row is focused, and that stays for the next
opening. CONNECT starts from the account kept in the profile
(`settings.dat`). SUBMIT checks, in order: a nickname (1538), an email
`x@y.z` (1539), a password (1540), VERIFY the same (1541); replacing the
kept account asks 1644 (NO first); then "Logging into account..." (1670)
until logged in or an error line (below).

| Login error (GP code) | Line |
|---|---|
| 0x004, 0x104, 0x202 | 1637 |
| 0x102, 0x201 | 765 |
| 0x103 | 766 |
| 0x105 | 768 |
| 0x106 | 769 |
| 0x108 | 771 |
| any other | 770 |

**The keyboard online** (`keyboard`, titles 683..688): the old value is the
starting text, which the first key replaces. Allowed: printable ASCII but
`!` `,` `\`, a space in the nickname only, none of `@ + : #` first. At most
30 (nickname, password, verify) or 50 (email) characters; past 26 the text
shows in `STRING_SMALL`. Passwords show one `*` per character. The nickname
alone is checked against the bad words ("Illegal name.", 1738). SELECT3
(SYMBOLS, shown here only) puts ``" # $ % & ' ( ) * + / : ; < = > ? [ ] ^ _ `
{ | } ~`` on the letter keys; CAPS leaves it. BACK discards the edit.

**ONLINE** (`online_main`): QUICK JOIN, SEARCH, CREATE (all to
`online_mode`: ARCADE or CAREER), FRIENDS, SCOREBOARD, SIGN OUT (1583); the
bottom line shows "ONLINE: <nickname>". BACK keeps the login.

**CREATE** (arcade, `online_arcade_create`): ACCESS (Public 691 / Private
692), MODS ALLOWED (NONE / STANDARD / PROTOTYPE, 1907..1909), PERFORMANCE
GROUP (GROUP G..A 716..722, ALL CARS 723), COLLISION (YES / NO); SUBMIT
hosts: "CREATING GAME..." (681) until the master has listed the game (the
first time only), then the LAN lobby (`link_lobby`) as in [LAN](#lan); a
failure shows jettext 110. The listing follows the session (players, racing).
While PERFORMANCE GROUP has the focus the CARS IN GROUP panel (every
`CARMENU` element) shows the group's cars (ALL CARS: one line, 1910; Any:
none), with a swoosh as it shows and hides. On a field the footer shows
CHANGE with its arrows, on SUBMIT the SUBMIT key (SEARCH the same).
COLLISION NO (an online setting only: a LAN game's cars always collide)
takes every car out of the contacts between bodies for the race: the cars
pass through one another, the track's contact unchanged. Whether they also
pass through the knock-over props is the original's rule too; Engstrom's
props are not placed by any race.

**SEARCH** (`online_arcade_search`; QUICK JOIN opens it too): MINIMUM
PLAYERS, STATUS (Waiting 667 / Racing 666 / Any 668), PERFORMANCE GROUP,
MODS ALLOWED, COLLISION (Any too); SUBMIT searches. QUICK JOIN waits 3 s
after the first game found, then joins the first one waiting (else the
first one): "JOINING GAME..." (680); none found asks jettext 109 (YES
first: CREATE).

**The results** (`online_arcade_results`): TITLE "SEARCHING..." (679), then
"select a game" (677) or "NO GAMES FOUND" (1548). Columns HOST NAME (at most
16 characters), USED (players in it), OPEN (free places), QUALITY (1 +
trunc(5 x quality) `+`, quality = 1 - ping x 0.0033); only games with 1..5
players and 1..5 free places are rows; best quality first, refreshed every
second, the selection staying on its game. The selected game's STATUS,
LEVEL, MODS ALLOWED, COLLISION show below. ACCEPT joins (hidden with no
row), REFRESH searches again, CREATE opens the create page, BACK stops.

**SCOREBOARD** (`online_stats`): a category (WORLD RANKING, TOP LAP TIMES,
TOP SHOW-OFF SCORE, PINK SLIPS) on the bar; nothing is asked on opening.
SELECT on TOP SHOW-OFF SCORE moves on to a district (576..584), on TOP LAP
TIMES to a district and then a route; otherwise it asks the table, at most
once a second, by turns around the player ("YOUR POSITION", 1606, the
first) and from the top ("TOP STATS", 1605): SEL_TEXT names the next ask
(1560 SELECT while a selector is still to choose). A selector's change sets
YOUR POSITION again; a new category clears the table. BACK goes back a
selector, then to ONLINE. "ACCESSING" (BUSYICON, BUSYTEXT) shows while a
request is out. Columns, headed RANK (1596) and NICKNAME (1559):

| Category | COL2 | COL3 | COL4 |
|---|---|---|---|
| world ranking | SCORE (568): the rating | WINS (564) | RACES (1612): wins + losses |
| lap times | LAP TIME (557), `mm:ss:hh` | CAR (559) | |
| Show Off | SCORE, with thousands | CAR | |
| pink slips | WINS | RACES: won + lost | WINNINGS (774), `$n` |

A row whose car is not known is left out. A total above 0 adds a last row
"TOTAL: n" (1662) under RANK. The player's own row is selected, else the
sixth. A YOUR POSITION answer without the player's name shows 1660 "Your
nickname was not found on this scoreboard!" and stays; a failed request
shows 602 and goes to ONLINE. The lap boards' routes: the original lists
the district's routes of three kinds (which kinds is open); Engstrom
lists its circuits, their reverses and its sprint (the routes whose best
laps are reported), captioned as the custom race's.

**FRIENDS and PLAYERS** (`online_friends`, `online_players`, each with an
options window). FRIENDS opens from ONLINE; inside a session, PLAYERS is
SELECT4 and FRIENDS SELECT5 (pad RB / LB), opened after this machine's
players are un-readied (as the original); BACK returns to the session's
window, and they follow the session's stage as its windows do. (The
original's keyboard has them on F2 / F1 in its DirectInput map only; the
keyboard map Engstrom reads has no key for them yet.) The lists refill every second: FRIENDS in the account's
record order, with the state (1968 Playing, 1493 Online, 1967 Offline)
and an icon, the first that fits: game invite received, invite sent,
friend request received, request sent, online. A sent request or invite
with no answer is forgotten after ten refills. PLAYERS lists the
session's other players, then the players met before (Engstrom keeps the
last 20). Below the list, the selected player's stats: RATING, RANK ("-"
for none), WINS, RACES (wins + losses) and DISCONNECTS as a share of the
races. A friend's options: a request received offers 707 accept / 708
decline (accepting one from a stranger asks 695 "Send friend request"
back); an invite received 710 / 711 / 712; otherwise 713 JOIN (a friend in
another game), 715 INVITE (while in a session) and 712 REMOVE (asks
1971). Joining or accepting an invite asks first (520 outside a session,
1598 as host, 1537 as client; a client joining needs no question), then
looks up the friend's game through the list server; a game not found
shows jettext 108. A player's options hold only 695, for one who is not a
friend; the voice items are unreachable on PC. The status sent to friends
is Online, or Playing with the game's location
(`juicedpc://<ip>:<port>/?session=<id>`), about a second after it
changes; the host's session id is random, as the original's.

The port: `engstrom::OnlineScreens`, `engstrom::ScoreboardScreen`,
`engstrom::SocialScreens`, `net::online::OnlinePlay`. Not yet: the online
career, voice. The CREATE and SEARCH choices are kept in the profile's
`settings.dat` (0x165, 0x19d) on SUBMIT, as the game does.

## Online career

ONLINE CAREER RACE (MODE SELECT's second row) needs the profile's career
past its intro (Engstrom's reading of the game's "career loaded"; else
english.txt 660) with cars in its garage (665). Then CREATE opens
`online_career_create`, SEARCH and QUICK JOIN `online_career_search`.

**CREATE**: ACCESS (691 Public / 692 Private); TEAM RACE, the drivers per
crew (492 SOLO, 493 "2,2,2 TEAM RACE", 494 "3 ON 3 TEAM RACE"; LEFT /
RIGHT wrap, more than one clears PINK SLIP); UPPER and LOWER CAR CLASS
(class indices 0..7, 0 the strongest: 800..1200 bhp, 700..799, and so on
to 0..199; RIGHT is stronger; UPPER shows its class's top power, LOWER its
bottom, `"%d "` + 484 "bhp"; each held at 0 and 7 with no sound, the other
bound following so that UPPER <= LOWER); CAR CRITERIA TYPE (184 None, 185
Territory, 186 Make, 187 Model; a press sets CRITERIA to 1); CAR CRITERIA
(territories 1..3 Japan, USA, Europe, lines 188 + v; makes 1..17, 193 + v;
models 1..52, the car table's order, 211 + v; "None" (164) for type None,
which does not change); PINK SLIP EVENT (on sets TEAM RACE SOLO);
COLLISION. On opening PINK SLIP is NO, and the classes are kept within the
garage's: UPPER no weaker than the weakest car's class, LOWER no stronger
than the best car's (by index: UPPER at most the weakest car's, LOWER at
least the best car's). Values are yellow (0xffecc003), red (0xffbc381d) when
the career cannot enter such a game: TEAM RACE above the crew's drivers
(the player included), the criteria with too few matching cars, the classes
with too few matching cars in range, PINK SLIP with 55 cars.

**SEARCH**: MINIMUM PLAYERS 1..5 (above 1 clears PINK SLIP), GAME STATUS
(Waiting, Racing, Any), TEAM RACE (1..3, Any; above 1 clears PINK SLIP), the
classes as CREATE, CRITERIA TYPE (None, Territory, Make, Model, Any),
CRITERIA (1..n, Any), PINK SLIP (on: TEAM RACE 1, MINIMUM PLAYERS 1),
COLLISION (NO, YES, Any). Not ported from the original: its CRITERIA TYPE
LEFT could not leave Model, and a TYPE press left a hidden CRITERIA of 1
that still filtered while "Any" or "None" was shown; a type with CRITERIA
"Any" was always refused (662). Engstrom's CRITERIA is "Any" whenever the
type has no values, and a type with CRITERIA "Any" tests no criterion.

**SUBMIT** (both) checks, in order: no cars (665), more drivers per crew
than the crew has (661), fewer cars of the criterion in the class range
than drivers (662), fewer of the criterion at all (663 territory, else 664),
a pink slip with 55 cars (1614); each refusal is a CONTINUE box. A pink
slip also needs autosave on (the original's box for that has no text);
Engstrom always autosaves. The choices are kept in the profile's
`settings.dat` (CREATE at 0x1b1, SEARCH at 0x1f9).

**The results** (`online_career_results`): a row is grey when the career
could not enter its game (the checks above, the pink slip's aside); the
details are STATUS, TEAM RACE, UPPER / LOWER CAR CLASS, CRITERIA TYPE,
CRITERIA, PINKSLIP (no COLLISION). Choosing a game (and QUICK JOIN's
pick, and a friend's game) runs the checks first. Joining a team race
brings the player and the crew mates' places (":CPU1", ":CPU2"), as the
host's own.

The port: `engstrom::OnlineCareerScreens`, `game::career` online_career.

### The session

Every machine follows the session's stage as on the LAN, with these
windows in place of the arcade game's:

- **The race type** (`instant_seltype`, in place of the car group): no
  SOLO on a session; a team race offers only RACE (SHOWOFF's row and the
  first bar go); SPRINT only with four entries at most, every machine's
  crew mates counted. The host's row value goes out as the car group's
  message (0 race, 1 Sprint, 2 Show Off) when the window opens and when it
  is chosen; clients show "please wait..." (1551) and highlight it.
  (The original's opening sends the row's index instead, which a client
  reads as Sprint while SHOWOFF stands where SPRINT was erased; Engstrom
  sends the value both times.) Engstrom greys SHOWOFF until a Show Off is
  raced over the network.
- **The setup pages** as the LAN game's; a Sprint or Show Off takes its
  district's first route of its kind, which the host sends as the route.
- **SELECT DRIVERS** (`cmsonlinecrewracesetup`, a team race only): the
  hired crew, a portrait each (`ui_crewmember_%02d`); the player is chosen
  at the start and cannot be taken out; "SELECT DRIVERS: " (1790) and the
  number still to choose; TYPE "2,2,2 TEAM RACE" (493) or "3 ON 3 TEAM
  RACE" (494); with all chosen the focus goes to CONTINUE, which only then
  goes on.
- **SELECT CARS** (`cmsonlineracesetup`): the garage's cars within the
  game's class range and criterion, " (D)" damaged, " (P)" prototype, then
  GO (29). One car per driver, in order; a chosen car is taken back by
  choosing it again; each pick goes out at once as that driver's car. A
  damaged car asks "Repair this car for" (462) with the cost and "ARE YOU
  SURE?" (86), YES paying from the career's money and repairing it; without
  the money "INSUFFICIENT CASH" (1884). With the last car chosen the
  highlight jumps to GO; GO with every driver's car -> PLEASE WAIT
  (`careerload`) -> the GRID.
- **GRID** (`cmsonlinegridwalk`): six slots, each entry's name, its car
  turning and its power ("%.0f " + 484 "bhp"), READY / NOT READY; it opens
  not ready. SELECT readies (or un-readies) all of this machine's drivers
  together; the launch count as `link_selcar`'s. A machine that leaves the
  set-up for PLAYERS or FRIENDS comes back to the GRID if it had reached
  it, else to the set-up's start.

BACK in any of them asks the session's question, and takes this machine's
drivers' ready back.

The race: a Circuit (laps as chosen), a Sprint (one run, at most four
racers) or a Show Off (morning, dry); points by place except a Show Off's
and a team race's; the leader's notices in a race only. The session's
career rules (`net::lan::CareerRules`): a pink slip races its two players
with no launch count, a team race's end counts down once one machine's crew
is all home, and each crew takes 10 / 6 / 4 points by its last car home.
A crew mate's car is driven by the AI (how the original steers them is
open), under its session name (":CPU1").

### Pink slips

A pink slip is two players, one car each, one race a session:

- **GRID**: SELECT (to ready) is refused with 55 cars in the garage
  ("Cannot enter a pinkslip race. You have reached the maximum number of
  cars allowed.", 1614) or without exactly two players ("You must have 2
  players for a pink slip race", 1531); else "WARNING! This is a pink slip
  event. If you lose you will forfeit your car!" (669) and "Accidental power
  loss or connection problem will also cause you to lose your car. Are you
  sure you want to continue?" (1942), NO first, YES readies. A ready player
  whose opponent leaves is un-readied. There is no launch count: the host
  launches with both ready.
- **The stake**, as the race starts: the raced car leaves the garage and
  the career is saved without it, so a crash or a lost connection loses
  it; then it is put back as the garage's last car. (The original puts
  back a copy rebuilt from the car's network record; Engstrom puts back the
  car itself, its wear and nitro kept.)
- **In the race**, quitting asks "Quitting will result in a race forfeit
  and loss of your car." (1599) and "ARE YOU SURE?" (86), unless the
  opponent has quit; its YES leaves the session, the host's too (the
  client then wins, the host gone).
- **Back in the lobby**: the higher lobby points of the two win (equal:
  a draw, nothing changes); with the opponent gone, the host wins when it
  had not finished first, a client loses. A win adds the opponent's car
  (as it raced, its fitted parts' levels unlocked for that model; in
  Engstrom without damage or wear and with a full nitro tank: what the
  original's holds beyond its network record is open); a loss removes the garage's last car (the staked
  one). "CONGRATULATIONS! You have won your opponent's car!" (670) or "BAD
  LUCK! You have lost your car!" (671), none on a draw; the career saved;
  then the session is left for ONLINE.
- **The race left** before the lobby: won when the player had finished
  first, the host had left, or (the host) the opponent had quit; else
  lost. The box shows on ONLINE (or the main menu).

The port: `game::career` online_pink_slip, `engstrom::OnlineCareerSetUp`.

## Open

- The startup screen's real duration, and whether the disclaimer's 5 s
  timer runs during it.
- Which sound file each UI sound name plays (to identify by ear).
- First boot with no profiles: the screens after CREATE NEW DRIVER.
