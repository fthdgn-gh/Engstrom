# The front end (design)

Milestone 5 of the [roadmap](../ROADMAP.md): the game starts like the
original, through its boot screens and menus, into an arcade race and back.
This is the plan for how the port builds it. What the original does is in
the format docs ([formats/ui-windows.md](../formats/ui-windows.md),
[formats/front-end.md](../formats/front-end.md) once written); this file
is about our own structure.

## Goals

- **Looks and behaves like the original**: the same windows (the game's
  `.ui` files and textures), the same order of screens, the same timings,
  transitions, menu feel and sounds.
- **Our own structure** ([CONVENTIONS.md](../CONVENTIONS.md), "Referring
  to the original game"): no class per original window handler; a small set
  of screen kinds, with the flow between screens kept as data.
- **Moddable** ([modding.md](modding.md), "Menus and HUD"): a mod can add a
  menu entry, a screen, or restyle one, without code where possible.
- **Frame-rate independent**: every UI rule (transitions, menu easing,
  repeat delays, timers) runs on the fixed 1/60 s step or on real seconds,
  never per drawn frame.
- **The game's saves stay read-only**: the port writes the arcade
  progress, lap records and career only to its own copies of the profiles,
  in the game's format ([formats/saves.md](../formats/saves.md)).

## Where it lives

```
src/frontend/        the navigator, menus, input, transitions, screens, flow
src/scene/ui/        drawing a window (UiScreen), as today; gains movies, 3d views, tickers, sliders
src/play/            the race as the viewer runs it today (driver, screens, effects, sound),
                     moved out of apps/viewer so the game and the viewer share it
src/apps/engstrom/   the game: a thin main that boots the front end
src/apps/viewer/     stays a developer tool, using play/ and frontend/
config/frontend.toml  the flow: which menu entry opens which screen
```

`frontend/` sits on `scene/`, `input/` and `audio/`; it does not know the
race. Starting a race goes through a small interface the app provides
(`frontend::RaceLauncher`: "run arcade race n, then tell me how it ended"),
so the front end can be tested without a track loaded.

## Moving between windows

The game mostly *switches*: choosing a menu entry closes every window and
opens the next one, so coming back to the main menu opens it afresh (its
rows slide in again, as the video shows) and only the remembered selection
carries over. Windows on top of others are the exception. So the port's
`frontend::Navigator` offers:

| Operation | What it does |
|---|---|
| `goTo(name)` | closes every window and opens `name` (nothing happens if `name` is already the bottom window); the default move |
| `goToAfterExit(name)` | the same once the top window's exit transitions have played (the main menu leaving uses it) |
| `open(name)` | opens a window on top of the others |
| `close()` | closes the top window; the one below shows as it was |
| `replace(name)` | `close` then `open` in one step |
| `overlay(name)` | a window drawn above the others and updated with them (the loading screens use it) |
| `message(box)` | a message box: text and choices (OK, YES/NO); modal or not; the answer goes back to the screen that asked; while one is up the windows behind draw only their frame elements |

Windows below the top are drawn every frame but not updated (no input, no
timers; 3d views keep turning). A screen asks for a move; the navigator
carries it out at the start of the next step, one move per step. Every
window remembers its menu selection when it closes and gets it back when
it opens again.

A black fade (alpha 1 to 0 over 1 s) can be started, as the game does
entering a race.

The port's own notices (a missing file, a setting it cannot apply, an
entry not ready yet) use the same in-game message box, never a dialog of
the operating system: not every target has one. Only problems before a
window exists are logged instead.

## Screens

A **screen** is a window plus the code that drives it. Most windows need no
code of their own; the kinds:

| Kind | Used by | What it does |
|---|---|---|
| `Timed` | disclaimer, legals | shows the window for a time; a key ends it after a minimum time (both from data) |
| `Movie` | the THQ and Juice Games logos, the intro | plays a movie; ends at its end, or on a key (with or without needing a fresh press) |
| `PressStart` | start | waits for any key; an idle timeout starts the attract demo |
| `Menu` | main menu, options page lists, extras | a menu whose entries' action words map to flow entries (below) |
| `Settings` | the options pages | rows of values (left/right), sliders, ticks, bound to settings by name |
| `Profiles` | profile manager | lists the profiles in the save folder; select loads one (read only) |
| `ArcadeSeries`, `ArcadeRaces` | the arcade screens | the series and race lists from `arcaderaces.txt` and the progress |
| `Loading` | loading | tips, the spinner; hands over to the race when it is loaded |
| `Mods` | mods (Engstrom's; the main menu's MODS) | the installed mods to switch and order, in the SOUNDTRACKS page's window ([modding.md](modding.md#the-mods-screen)) |

Screen kinds are registered by name (`frontend::ScreenRegistry`); a window
names its kind in the flow file, so a mod can add a window and reuse a kind.

## The flow as data

`config/frontend.toml` (a mod's copy changes what it names; TOML,
[modding.md](modding.md#config-files)) gives each window its screen kind
and settings (times, the next window) and says what its menu actions do:

```toml
[window.disclaimer]   # no skip; 3 s on screen (the game's 5 s timer runs during loading)
kind = "Timed"
time = 3.0
next = "legals"

[window.menu]
kind       = "Menu"
on.instant = "goto arcade_championship"
on.quit    = "message quit_to_windows"
on.back    = "message lose_progress"     # YES: goto start, NO: stay

[message.lose_progress]
choices = "yesno"
lines   = [1528]                         # english.txt lines
on.yes  = "goto start"
```

Entries the port cannot run yet (online, multiplay) point at a
"not yet" message, so every menu entry does something visible.

## Menus, input, sounds

From the decode, implemented once in `frontend::Menu` (used by every
screen):

- UI actions only (`input::Actions` "UI": UP/DOWN/LEFT/RIGHT, SELECT,
  BACK...); a held direction repeats after 0.25 s, then every 0.075 s;
- no wrap-around; vertical menus skip disabled items (drawn greyed),
  horizontal ones do not;
- the highlight eases toward the selection (`pos += (sel - pos) x dt x
  10`); items slide in one after another, 8 a second, each with a swoosh;
  a move plays the select sound, SELECT the click;
- each window remembers its last selection (the main menu reopens on the
  row last used);
- any input while transitions run completes them at once, and is still
  acted on (Enter during the main menu's slide-in opens the remembered
  entry).

The menu's logic (selection, easing, repeat, sounds) lives in
`frontend::Menu` and works on a window interface, as the race HUD does
(`game::HudWindow`), so it is unit-tested without a GPU; `UiScreen` only
draws what it is told. The results, pause and replay menus move onto the
same `Menu`.

## Drawing (scene/ui)

`UiScreen` already draws boxes, text, menus, dials and meters. It gains:

- the transitions as the game runs them (FADEIN, GROW, the four slides,
  the flash; the GROW_* variants and diagonal slides animate nothing in
  the game, so they show at once: the video agrees, e.g. the profile
  manager's vertical line appears whole while its highlight row slides in);
- **movies**: a `Movie` element plays a Bink movie in its rectangle (one at
  a time, looped or not) through a `video::Decoder` interface;
- **3d views**: a car on its turntable (the race list's car), a camera and
  an atmosphere, drawn with the existing car renderer;
- **tickers**: scrolling text (the footers, help lines);
- sliders and colour charts when the options and garage need them.

### Wide screens

The game stretches its windows (laid out in screen fractions) across any
screen. The port does the same up to 16:9. On a wider screen (an
ultrawide monitor, a phone's 20-21:9, a window pulled wide) every window,
the menus' and the race HUD's, is drawn in a centred 16:9 area of the
screen (`gfx::Device::setAreaAspect`, `play::ScreenSettings::layoutAspect`);
a race's 3D still fills the whole width, with a wider lens
(`game::CameraLens::widening`). The menus' side bars glow: the
area's picture scaled to the screen's width, blurred and darkened to 45 %
(`gfx::FrameParams::sideGlow`; the GPU halves the area with blits down
to some 30 pixels across and stretches that over the bars). `side-glow =
false` in settings.toml's `[display]` leaves them black. The Vita's
screen is no wider than 16:9 and has none.

`UiScreen` itself, handed a width wider than 16:9 (which Engstrom no
longer does: it hands it the area's), lays its window out in a centred
16:9 area of that width, so nothing stretches further. Within that:

- a box, movie or meter side at the area's edge (within 1 %) goes on to
  the screen's: the frame art, the footer bar and the background movies
  fill the width;
- a menu only when it spans the area (a bar list such as `BACKMENU`);
- text never, so it stays where it is at 16:9;
- a movie widened past the area keeps the area's shape, cut at the top and
  bottom.

The race HUD (every `hud_*` window) then goes further: its left-hand elements
(centred left of 0.3 in the window file: laps, times, the map) keep to the
screen's left edge and its right-hand ones (right of 0.7: the position,
the rev counter) to the right, each group at its 16:9 shapes; the rest
(messages, the countdown, the rivals' markers) stay centred. The group is
the element's in the file, so markers moved by code never change sides.
`UiScreen::setWideEdges`; the `--ui-anchored` layout parts them the same
way.

Text (the native size, the default) is the game's font files for the
screen at their own size, as the game, except: below 720 lines (the PS
Vita) the files for twice the screen at half size, and from 2160 lines the
game's text for the screen n times smaller at n times its size (n whole
1080s: 4K is the game's 1920 x 1080 twice over). Past its 1600 files the
game's text would shrink against the boxes; a whole multiple keeps the
game's proportions and sharp pixels. `nativeTextFactor` in
`scene/ui/ui_screen.cpp`.

The race HUD follows the same rule (it stays in the area, not at the
screen's corners). `UiScreen::span`, `UiScreen::areaWidth`. The anchored
4:3 layout (`--ui-anchored`, testing) is kept for comparison.

## Control mapping (a screen of our own)

The game's PC controller page (`opts_ctl_pc`) is an empty frame: the game
fills it with DirectInput's own device-mapping dialog, a dialog of the
operating system that the port has neither the reason nor (on most
targets) the means to show. The port draws its own mapping screen in that
frame, in the game's look (its fonts, lists and value rows): the actions of
the game's maps (DRIVER1 for driving, UI for the menus), each with its
bindings, a binding changed by pressing the key, button or axis wanted, and
a return to the game's defaults. The result is saved as the user's controls
file, which the port already reads over the game's
(`input::userControlsFile`). Its own texts are port strings, named, so
language packs can translate them ([modding.md](modding.md), "Languages").

Built as `play::ControlsScreen` (window kind `OptionsControls`):

- **Presets** (the first row, LEFT / RIGHT; `config/controls.toml`
  `presets`): **CLASSIC**, the game's own bindings; **MODERN**
  (`config/controls-modern.toml`, in the port's controls syntax: WASD,
  SPACE handbrake, SHIFT nitro, E / Q gears; on a pad RT / LT, A handbrake,
  X nitro, B reverse, RB / LB gears; the crew orders moved to 1-4); and
  **CUSTOM**, the player's own bindings. Changing a binding makes the
  page CUSTOM, starting from the preset on show; RESET TO DEFAULTS goes
  back to CLASSIC. The preset and CUSTOM's bindings are the driver's: kept
  in their profile's `engstrom.dat` (the `Controls` section,
  [formats/saves.md](../formats/saves.md#engstromdat)); with no driver in
  use, or one who has not left this page with DONE yet, the machine's
  (`settings.toml`'s `[controls] preset` and `controls.toml`). Races load
  them as they start (`play::PlayerControls`). A mod can add a preset with
  its own file.

- **HOLD BRAKE TO REVERSE** (the port's; the row under the preset): YES,
  BRAKE held for a quarter of a second at a standstill puts the car in
  reverse, and BRAKE then drives it backwards until let go (THROTTLE goes
  forward again, as after REVERSE); REVERSE still works either way. Each
  preset sets it as it is chosen (`brake-reverses` in `config/controls.toml`:
  on, but CLASSIC, the game's REVERSE alone); kept with the preset (the
  driver's Controls section, else `settings.toml`'s `[controls]
  brake-reverses`). The game itself has REVERSE alone.
- **Rows**: `config/controls.toml`, the driving actions in order, steering
  as two rows (left, right). Each row's name is the game's own for that
  control, from the DirectInput sections of `controls_dx9_<language>.txt`
  ('Steer Left', 'Horn'), so it follows the game's language; the file's
  `label` stands in where the game has none (Reset Car).
- **Columns**: KEYBOARD and PAD. A pad's buttons are named after its family
  layout (A/B/X/Y, CROSS/CIRCLE/SQUARE/TRIANGLE, or the mirrored B/A/Y/X), from the
  first pad connected; wheels and other joysticks keep the game's
  bindings (they are written back untouched).
- **Rebinding**: SELECT on a cell, then the key, button or stick. What is
  held as the wait starts counts only once let go; ESC or 8 s gives up.
  Steering takes a stick (the whole axis, both rows) or a key or button
  per row (a pair, ramped like the keyboard's: Attack 1.5, Decay 3.0); a
  one-way action takes a stick in the direction pushed, a trigger, or a
  button. A control already driving another action moves: that action
  loses it (a steering pair loses both sides), on the page or not.
- **DONE** keeps the preset and, for CUSTOM, the bindings (the driver's
  section, else `controls.toml` in the settings folder): their other maps
  and actions kept, and for every action on the page, or that the preset
  changed, all its bindings, since a user binding of an action replaces all
  the game's for it. **BACK** leaves without writing. Races read them as
  they start; the menus' own (the UI map) as a driver is taken up and as
  OPTIONS is left.
- The keyboard horn: the game binds H only in its DirectInput section,
  which the port does not read, so the horn has no key until one is bound
  here.

## Setup (what JuicedConfig sets, in the game)

The original sets part of its options outside the game: `JuicedConfig.exe`
writes the display adapter, resolution and colour depth, windowed mode,
widescreen, shader quality, antialiasing, threaded rendering, the
language, audio flags and a steering option to the registry
([formats/startup.md](../formats/startup.md#settings)), and the game only
reads them. The port has no separate launcher and no registry on most
targets, so these become an in-game **Setup** page beside the options, in
the game's look, saved in the port's own settings file. What the port does
differently (any window size, its shader tiers, its audio backend) is
offered as the port's own values; settings that need the renderer rebuilt
apply when the page is left. What each of JuicedConfig's values means
exactly (the audio flag bits, the shader levels, the steering option) is a
decode to do before the page is built.

### Display (built)

The first part of it is the OPTIONS menu's **DISPLAY** row (after
GRAPHICS; not in a race's OPTIONS, and not on a device that always draws
its whole screen at its own size: the Vita, the consoles, phones;
`platform::displayChangeable`; WIDESCREEN keeps its setting there, on by
default), a page of the port's laid out from the
GRAPHICS page's window (`opts_display`, `ui = "opts_graphics"` in
config/frontend.toml: four of its rows moved up, the others away). Its
rows: **RESOLUTION** (the window's size: config/display.toml's list, those
that fit the desktop, and the desktop's own; in full screen it shows the
desktop's size and does not change), **DISPLAY** (WINDOW or FULL SCREEN,
the desktop's own resolution, borderless), **WIDESCREEN** (the game's
16:9 lenses) and **ANTI-ALIASING** (OFF, 2X, 4X or 8X: multisampling of
the window's frames and of a race's scene texture, fewer samples where the
GPU has no more; `gfx::Device::setMultisample`, `antialiasing` in
`[display]`). The game's is the same kind (the back buffer's
multisampling, set outside the game), but its races, drawn through its
scene texture, never had it; OFF, as the game's default, keeps that look.
With it on, the light flares take the game's path for GPUs without
occlusion queries (full strength, depth-tested: lamps inside a car's body
hide their glow), the multisampled depth being unreadable to the port's
test. DONE takes them up at once and asks "Keep this display?":
YES saves them (`[display]` in settings.toml); NO, or no answer in 15
seconds (the message's `timeout`), puts the display back as it was. A
first run takes them from the original game's registry
([formats/startup.md](../formats/startup.md#settings)). The page's words
are in config/display.toml for language packs.

## Prompts

The game shows key prompts as pictures: the PC's keyboard keys
(`ui_selecta_e` Enter, `ui_back_e` Esc, `ui_selectb_e` Page Down,
`ui_selectc_e` Tab, one set per language), and texts such as PRESS ENTER.
The PC data has no pad pictures (only whole-controller pictures of the
console versions), but its text keeps the consoles' lines (PRESS START,
english.txt 22). The port is played with a pad alone too (consoles,
handhelds, a machine without a keyboard), so the prompts follow the device
used last:

- **Which device** (`input::PromptDeviceTracker`): a key newly pressed
  switches to the keyboard; a pad's button newly pressed, or a stick or
  trigger newly past half way, to that pad. With no keyboard attached and
  a pad there, the pad from the start.
- **Pictures**: `config/prompts.toml` names the UI action each prompt
  texture stands for (`ui_selecta` SELECT, `ui_back` BACK, `ui_selectb`
  SELECT2, `ui_selectc` SELECT3). The prompt shows Engstrom's picture of
  the control that action is bound to in the controls' UI map (so a
  rebinding shows), the game's rough key pictures replaced: on the
  keyboard a key cap (the sheet `data/prompts/keys.png`: Enter's arrow,
  ESC, PG over UP or DN, Tab's arrow to a bar...), with a pad the pad
  control's glyph, cut from the layout's sheet
  `data/prompts/<layout>.png` (64 × 64 cells, named in order in
  `<layout>.toml`; each sheet decoded once) (`play::PromptPictures`,
  through `scene::UiScreen::setPromptPictures`).
  A picture the game draws of its own keys for two driving actions (the
  crew panel's Q W, A S, Z X; `config/prompts.toml`'s `[pairs]`) shows
  the two controls bound to them in the player's controls preset, on
  either device: pad glyphs, or key caps (the sheet `data/prompts/keys.png`,
  glyphs named after the controls files' keys), side by side and cropped to
  fill the slot. A port picture is drawn whole (not by the game texture's UVs).
  The layout is the pad's face buttons: `letters` (A bottom, B right, X
  left, Y top), `letters-mirrored` (the same letters, B bottom and A
  right), `shapes` (cross, circle, square, triangle); any other pad takes
  `letters`. On a `letters-mirrored` (Nintendo) pad the menus confirm with
  A and go back with B, as that pad's own software does: the UI map's
  bottom and right buttons trade places (`input::menuButton`), and its
  prompts show the button read; driving stays by place. The pictures are Engstrom's own, drawn by
  `tools/make_prompts.py`, with the buttons' common markings, in the
  game's prompt colours: white like its key pictures (ESC, the Enter
  arrow), a button drawn as its outline and its marking, the bar showing
  through.
- **Texts**: a window's `captions` in the flow file can give a pad line,
  `"PRESS:24|22"`: PRESS ENTER, or PRESS START with a pad; and after it
  one of Engstrom's texts for the screen (`config/strings.toml`),
  `"PRESS:24|22|touch.tap"`: TAP THE SCREEN while the screen is what the
  player uses (a touchscreen, from the start and after each tap, till a
  key or a pad's button is pressed).

- **A pad disconnected** (the port's; the PC game has no such case): while
  the prompts show a pad, a pad gone pauses a race (its pause menu, as
  PAUSE opens it), and in the menus shows the consoles' line, "Please
  reconnect the controller to controller port " (english.txt 1516) and 1
  (`message.controller_lost`), OK by any device.
- **Without a keyboard** everything is reached on a pad: the menus, the
  name keyboard (its keys by the D-pad, CAPS on SELECT2), a race and its
  pause (START). Tested with the virtual pad of `--keys` (`pad_a`...).

**Open**: the race screens' prompts (results, replay) not yet looked at
with a pad; which pad is player 1 when several are connected (the first).

## Movies

The title screen, the main menu and the options pages sit on full-screen
movies, so without them the front end is on black. The game's movies are
Bink 1 (`BIKi`). The port needs a decoder behind a small interface
(`video::Decoder`: open, the next frame as RGBA or YUV, audio, length), one
backend per target like the other interfaces. Built (2026-11-26):
**FFmpeg's libavcodec** (LGPL, compatible with our GPL), static, with only
the Bink decoders and, for mods, WebM (VP8, VP9), Ogg (Theora) with Vorbis
and Opus: plain C with no other dependency, so it builds wherever we have a
C compiler (`tools/build_ffmpeg.sh`); a target where it cannot be built gets
another `video::Decoder` backend or `video/none` (no movies). The movies'
sound plays through the front end's mixer (docs/formats/movies.md). The front-end music is the `music1` loop
(9.7 s), already playable by the audio code.

## When Engstrom cannot start

Anything that stops Engstrom (`engstrom` catches it in `main`) is shown on
a screen of its own before it quits, never as a silent exit or an OS
dialog: `play::showProblem` opens a window and draws in Engstrom's own
font (Noto Sans, `data/fonts`, compiled in with the texts: `play::TextFont`,
stb_truetype), so it needs none of the game's files nor the port's
`config/` and `data/`. Its texts are in every language the game has
(`data/error-screen.toml`, Engstrom's own translations), shown in turn, 12 s
each with a short fade, the player's language first (the GAME page's
LANGUAGE, else the system's), with the language and its number at the
bottom. One text size fits every language (the longest one sets it). If
the font cannot be set up, the pixel font shows it in English. It shows:

- what is wrong, as a `play::Problem` (thrown as `play::ProblemError`
  where it is found), or an exception's own text ("Engstrom stopped");
- where Engstrom looked, each place with how it came to it and what it
  found there: not set, no such folder, no `scripts.dat` in it, or the
  files missing from an install found (`play::resolveGameFolder` checks
  what Engstrom cannot do without: `scripts.dat`, `ui.dat`,
  `textures.dat`, `mesh.dat`, `models.dat`, `effects.dat`, `carmesh.dat`,
  `cartextures.dat`, `cars/`, `tracks/`; a missing `audio/` or `movies/`
  is only logged, and Engstrom goes on without sound or movies);
- what to do, by platform: on the desktop, put Engstrom in the Juiced
  folder or start it once with `--game DIR`; on a phone, choose the Juiced
  folder (the system's picker) or copy the install into the app's folder;
  on a console, copy the install into its folder
  (`platform::gameFolderHints`). Only the places that fit the platform are
  listed: the folder remembered from `--game` only where there is a
  command line (`platform::hasCommandLine`), Engstrom's own folder not on
  a phone (it is inside the app);
- where the log is (the same text is written there first).

Any key or button quits (keys held as it opens count once let go). The
text shrinks to fit small screens (the Vita's). Testing: `--shots DIR`
saves `problem-<language>.png` for each language and quits;
`ENGSTROM_NO_GAME_SEARCH` (dev builds) makes the search find nothing;
`error_screen_test` checks that every language has every text with the
same `{n}` and every letter has a glyph in the font.

## Saves and progress

Nothing is written. The profiles in the save folder are listed and a
profile can be "loaded" for its name, but the arcade progress is not read
yet: on PC it is not in a separate file (no `ArcadeUnlock.sav` exists in a
profile that has won races); it is most likely inside the profile's
`juicey.dat`, which is not decoded. So every launch starts arcade fresh
(series 1, races 1 to 4 open) and wins unlock races and series for the
session only. Reading `juicey.dat` (read only) is a decode to do when we
want the player's own progress.

## Order of work

1. `frontend/` core: the navigator, screens, `Menu`, input, transitions,
   message boxes, the flow file; unit tests for each (no GPU).
2. `apps/engstrom`: boot into `start` -> `menu`, the QUIT box, the menu
   entries not ready yet answering with a message. The movie decision first.
3. `play/`: move the race presentation out of the viewer, as a pure move
   in its own commit (the six replays must still match).
4. Arcade: series and race lists, loading, the race, the results, back to
   the list with the next race selected; progress for the session.
5. Movies (the backgrounds), the turntable car, the menu music.
6. Boot screens (disclaimer, legals, logo movies, intro), the attract demo.
7. Needs a decode first: the options pages (which setting each row is,
   AUTOSAVING, the black gap before the graphics page), the profile manager
   and the save folder, the extras.
8. The control mapping screen and the Setup page (the port's own, above).

## Status (2026-12-02)

Done: steps 1-3; step 4's loop (series list, race list, loading screen, the
race through `play::TrackSession`, back to the list with the race ticked and
the next selected, the arcade results on news); the race's pause menu
(CONTINUE, RESTART, ABANDON RACE) and "Quit Replay?" (`play::PauseMenu`;
docs/formats/race-hud.md, "The pause"); movies with their sound (step 5); the boot (step 6);
the turntable car and the route map on the race list, the cars' bhp, the
loading spinner's animation, the pause menu's OPTIONS pages, the profile
manager, the options, extras, career and custom race. Not yet: multiplayer,
the menu sounds' choice of sample (to check by ear).

## Open

The OPEN points from the decodes, by the step they block, are kept in the
research notes; the ones that need the running game are checked with the
user before that step.
