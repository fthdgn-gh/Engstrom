# Modding

The plan for letting players add their own cars, routes, maps, parts, music
and game modes, and change existing ones, without the original tools. It is
a design agreed before the work: each piece lands with the system it
touches, and this page follows what is built. The roadmap tracks it as
milestone 11.

## Principles

- **The original game is the first mod.** Everything the port reads comes
  through one layered file system; the user's Juiced install is its bottom
  layer, mods sit above it.
- **Mods never ship the game's own files.** A mod brings its own content
  and may refer to the base game's files by path (a new car reusing a base
  car's wheels). See the README's Legal section.
- **Adding must not mean copying.** A mod that adds one car does not replace
  `cardefs.txt`; two such mods work together.
- **Data first, scripts for rules.** Most of what a mod changes is data in
  the game's documented formats (`docs/formats/`) or open ones. Rules data
  cannot express are written in Lua.
- **The simulation stays the port's.** Scripts see race events and set
  rules, HUD text and results; they do not reach into the physics, and they
  run on the fixed simulation step so replays stay exact.
- **Every target.** Nothing in the design needs a desktop: no native
  plugins, small decoders, content loaded when it is used (PS Vita).

## Layers

```
base     the user's Juiced install: the .dat archives and loose folders
port     the port's own data: config/, fixes, defaults
mods     each enabled mod, in load order; a later one wins
user     the player's own: music/ and sounds/ beside settings.toml
```

A file in a higher layer replaces the same path below it; a new path adds.
`core::GameFiles` is the one way game code reads files today, so it becomes
this layered system: mounting `.dat` archives stays the base layer's
business. Loose files in a mod are matched ignoring case, as the base
game's are.

## Registries and ids

The game keeps its things in whole-file lists (`cardefs.txt`,
`arcaderaces.txt`, the part files, `cmscrews.txt`). The port builds a
**registry** per kind from every layer:

- the base files are read as they are;
- a mod adds **fragments** (for example `cars/<car>/cardef.txt`, one
  `[BeginCar]` block), merged by id: a new id adds, an existing one
  replaces;
- every entry has a namespaced id, `base:350z`, `skyline-r34:skyline`.

**Built for parts:** a mod adds parts with files in its `parts/` folder,
in the game's format (`[BeginMod] <TYPE>` ... `[EndMod]`,
docs/formats/car-dynamics.md, Upgrades), any file names. They come after
the game's parts (and those of mods loaded before), so the game's part
numbers stay; each part keeps the id of the mod that added it, and the
arcade's random parts are drawn from all of them by level. A mod can still
replace a whole part file (`scripts/turbos.txt`). Ids for parts in the
port's own saves are still to come.

**Built for cars** (custom race so far): a mod adds a car the player's
install has (a cut one) or replaces one's entry:

- `cardefs/*.txt`: `[BeginCar]` blocks, read after the game's
  `cardefs.txt` (`assets::readCarDefsText`); an id again replaces the
  game's entry in its place. `BORROW <car>` (docs/formats/car-defs.md)
  finds parts and wheels in another car of the player's install.
- `config/car-table.toml`: its place, past the game's 52 (the numbered
  list layers); the game's saves keep no lock there, so it is never locked.
- `config/car-groups.toml`: custom race's groups it is in
  (`[[car]] id, groups = ["B", "ALL"]`, `assets::addModCarGroups`).
- `config/car-classes.toml`: its cornering class (layers merge by key).
- A car without a `_ui` archive uses its own on the menus.
- Its files may come as a folder in the mod, `cars/<id>/` mirroring an
  archive (`models/<id>_stock.boh`, ...): no `cars/<id>.dat` is needed, in
  the install or the mod.
- An install unpacked by the modding tools (no `.dat`, the archives'
  folders instead) runs as it is, as in the game
  (docs/formats/dat-archive.md, "Folders and loose files").

The career and arcade lists stop at the game's 52 cars (their saves'
fixed places): a mod's car is not offered there yet.

### Cars from the modding tools

Players of the original game add cars with sidecr3w's tools: the
J1CustomCars plugin (CCM) on an unpacked install, the Juiced Blender Kit,
and OpenJuice. Their cars sit in the install itself, so Engstrom reads them
there, with no `mod.toml` (`assets::loadCarDefs`, `assets/car/car_tool_settings.h`):

- the car: its `[BeginCar]` block in `scripts/cardefs.txt`, the quoted name
  on that line, `scripts/dynamic_<id>.txt`, and its files in
  `cars/<id>/` (or `cars/<id>.dat`); `cars/<id>_ui/` is optional;
- `plugins/J1CustomCars/custom_cars.ini` (added cars: `Name`, `Drive`,
  `CareerUnlockRaces`, `UsedByCareerAI`) and `default_cars.ini` (the game's
  cars: `Drive`, `CareerUnlockRaces`), keys in any case, `=` or spaces;
  `custom_manufacturers.ini` is read (its makes are not used yet);
- OpenJuice's keys in the block: `DRIVE`, `CAREERUNLOCKRACES`,
  `USEDBYCAREERAI`, `ARCADE`. The tool's file wins over the block;
- `Drive` (FWD, RWD, 4WD or AWD) sets the driven wheels over the physics
  file's (front 0, 1; rear 2, 3) and so the shown drivetrain;
- a `.dds` texture where its `.ddt` is missing (cars, props, menus, a make's
  `ui_<id>` logo);
- in the physics file, a key the game does not know is passed over and
  nothing after `[EndCar]` is read into the car, as in the game. CCM's
  gearboxes work as its plugin makes them: `ShiftTime` and
  `ShiftTimeVariation`, 7 and 8 forward gears, and `[BeginGearbox]`
  variants after `[EndCar]` sold in the career's workshop
  (docs/formats/car-dynamics.md, "Clutch and gearbox").

A car that is not one of the game's 52 is never locked. Custom race lists
it where `arcadeunlock.txt` puts it (CCM writes its cars there when "In the
arcade mode" is ticked); one that `custom_cars.ini` does not list joins
ALL CARS; `ARCADE FALSE` keeps it out. Lap records are not saved for
these cars yet (the record file keeps a car by its table place).

**Car packages.** J1CustomCars packs a car as a `.j1car` file (its folders,
physics, cardefs block, engine sound and make, compressed with zstd).
Put one in `mods/`: at start Engstrom makes it the mod `mods/<car>/`
(`assets::importCarPackages`), the install untouched. The mod mirrors the
package's paths (`cars/<car>/`, `scripts/dynamic_<car>.txt`,
`audio/cars/<sound>/`, `ui/textures/ui_<make>`), its block goes into
`cardefs/<car>.txt` with the package's settings as OpenJuice's keys (the
quoted name, `DRIVE`, `CAREERUNLOCKRACES`, `USEDBYCAREERAI`, `ARCADE`;
without an `Arcade` line a package from before plugin 0.9.0 is in the
arcade, a later one is not, as the plugin reads them), a
custom make into the mod's `plugins/J1CustomCars/custom_manufacturers.ini`
(every layer's makes are read), and `engstrom-j1car.toml` marks the folder
as an import: a changed package (version or size) replaces it, a folder
without the marker is never touched. Nothing in a package is trusted: the
manifest and every path are checked first (only a car's kinds of file, in
its own folders; no `..`, no device names, no name twice), the sizes must
add up to the data exactly, a file that starts like a program or an
archive refuses the package, and a package for one of the game's cars, or
whose one `[BeginCar]` block is for another car, is refused; a refused or broken package leaves nothing behind. It is unpacked
in the user folder's `mod-downloads/j1car/` and swapped in. The Vita does
not unpack them (the plugin's 128 MB window): unpack on a computer and copy
the mod. The format, as the plugin documents it: the magic `J1CAR` 0x1A 0
0, the format (1) and the manifest's size (32 bits each), the manifest
(`key=value` lines, `[Cardefs]` … `[EndCardefs]`, `[Files]` lines of size
and path), then one zstd frame holding the files in that order. Read with
zstd's own decoder (BSD, `cmake/Dependencies.cmake`).

In the career (docs/formats/career.md, "Added cars"): the dealer sells an
added car with `CareerUnlockRaces`, rivals drive it with `UsedByCareerAI
true`, `custom_manufacturers.ini`'s makes have their names and logos, and
its unlocks are saved in the profile as J1CustomCars saves them
(`J1CustomCars.sav`) and in `engstrom.dat` (docs/formats/saves.md, "Added
cars").

Kinds: cars, paints, tracks and routes, races, parts (and horns), crews,
districts, HUD windows, music, game modes. The port's own `config/` tables
(`districts.toml`, `record-routes.toml`) are the base layer of theirs.

**Ids, not positions.** The game stores a fitted part as its position in its
file (`docs/formats/car-dynamics.md`, Upgrades), which a mod adding a part
would shift. The port's own saves store ids. Saves written in the game's
format keep positions, for the base game's parts only.

## Config files

The tables the game keeps in its executable rather than its data files
(the districts, the lap records' route order, the weather presets, the
front end's flow...) are the port's own files in `config/`, in
[TOML](https://toml.io): comments, `key = value`, `[tables]`, typed values
(strings, numbers, `true`/`false`, `[lists]`). They are read with toml++
through `core/config_file.h`, whose errors name the file and the line.
`mod.toml` is TOML too. The game's own files keep their formats: the port
reads them as they are.

| File | Holds |
|---|---|
| `districts.toml` | `"<track>" = "<district>"`: the intro caption's district |
| `scattered-effects.toml` | `"<track>" = "<effect>"`: leaves or litter along the racing line |
| `record-routes.toml` | `<slot> = "<world>"`: the lap records' route order |
| `weather.toml` | `[<preset>]`: what each kind of weather brings |
| `frontend.toml` | `[window.<name>]`, `[message.<name>]`, `on.<action>`: the front end's flow |

The port's file is read first, then each enabled mod's `config/<name>` in
load order, and each changes only what it names: windows, message boxes
and their actions (`frontend.toml`), presets (`weather.toml`, a preset
named again replaced whole), tracks (`districts.toml`,
`scattered-effects.toml`), route slots (`record-routes.toml`). So a mod
adds a weather preset or reroutes one menu entry with a file of a few
lines, and mods that touch different entries work together
(`core::GameFiles::readConfigLayers`).

## Formats

Each kind of asset has importers that build the same structures in memory:

| Kind | The game's | Also accepted |
|---|---|---|
| Models | `.d8m`, `.boh` | glTF |
| Textures | `.ddt` | PNG, DDS |
| Physics, definitions | the game's text files | (as they are: readable and documented) |
| Sound | the game's banks and streams (WMA) | OGG, Opus, MP3, FLAC, WAV, M4A (AAC, ALAC) |

**Audio** is decoded by FFmpeg, which every target builds already for the
movies and the game's WMA music (`tools/build_ffmpeg.sh`): its Vorbis,
Opus, MP3, FLAC, AAC, ALAC and PCM decoders cover the formats players have,
with no second decoder library. FFmpeg reads the tags too (ID3, Vorbis
comments, MP4 and ASF; `video::readTags`). See "Sound packs" below.

## Sound packs

Players' music and sounds in place of the game's, from two places: each
enabled mod's folders and the player's own beside `settings.toml` (the
user layer, kept out of `mods/` so a GET MODS update, which replaces a
mod's whole folder, never touches them). `core/sound_files.h` lists them:
the mods in load order, then the player's; the files of a folder by name.
A file is a sound by its extension (`.ogg .opus .mp3 .flac .wav .m4a`).

| Folder | What it does |
|---|---|
| `music/` | tracks added to the soundtrack after the game's: ticked on the SOUNDTRACKS page like them (by `<mod id>/<file>` or `user/<file>`), played whole in races |
| `music/menu/` | the menu music in place of the 9.7 s `music1` loop: the files of the last source that has the folder (the player's over the mods', a later mod's over an earlier's), each played whole, in turn |
| `sounds/ui/` | the menus' sounds (the `ui/ui/ui` bank) by name: `select`, `click`, `warning`, `speech`, `RingOut`, `RingIn`, `Dial`, `No`, `Swoosh` |
| `sounds/race/` | the race's sounds that no car makes (`ui/race/race`): `select`, `click`, `warning`, `speech`, `Swoosh`, `Wipeout`, `Count` |
| `sounds/cruise/` | Show Off's crowd calls (`cruise/cruise`): `hk_highspeed`, `hk_doughnut`, `hk_uturn`, `hk_360`, `hk_180`, `hk_boomerang`, `hk_jturn`, `hk_drift` |

A sound replaces the one whose name is its file name without the extension,
case ignored (`sounds/ui/Select.ogg` is `select`); the last source wins. A
replacement is decoded whole when its bank loads, so it is cut at 20 s
(`play::kMaxReplacementSeconds`); one that cannot be decoded leaves the
game's. The cars' sounds stay the game's: the engines, the `3d` and `wet`
banks (crashes, skids, gears, nitro, the road), and the workshop's horns
(`carhorn1`-`6` in the UI bank), as do the spoken lines (the streamed
`speech/*` banks: a later step) and the movies. (`speech` in the tables is
a sample of the sound banks, not a spoken line.)

A track's title is "artist - title" from its tags, else its title, else
its file name. Tags are read once and kept in `music-tags.txt` in the
player's folder (by path, size and time; one no longer found is dropped),
so a large folder costs one read of each new file. Letters a title has
that the game's fonts lack are added to them (accents made, other
alphabets from Engstrom's Noto Sans: `scene::UiScreen::setTextLetters`);
a title in a script Noto Sans lacks too (CJK, emoji) shows the file name
instead, when that can be drawn.
Tracks are streamed as they play; a menu track that cannot be decoded is
dropped from the turn, and with none left the game's loop plays.

## Challenges

A mod adds series of five challenges (time trial, perfect lap, speed, speed
sprint, showoff) to the main menu's CHALLENGE SERIES with a
`config/challenge-series.toml`: [challenge-series.md](challenge-series.md).
The row is there only when a mod brings some; EX's Challenge Series does.

## Arcade series

A mod adds arcade races of any type, with their own opponents, on a row of
their own in the main menu with a `config/arcade-series.toml`:
[arcade-series.md](arcade-series.md). EX's Arcade Remix does.

## Ghosts

A mod switches on the ghost of the player's best run, and picks its colour,
with a `config/ghosts.toml`: [ghosts.md](ghosts.md). EX's Ghosts does.

## Camera views

A mod adds views to the camera button and sets the field of view with a
`config/cameras.toml`: [camera-views.md](camera-views.md). EX's Cameras does.

## Rivals

A mod makes the opponents slower or quicker, with more or less catch-up and
mistakes, with a `config/rivals.toml`: [rivals.md](rivals.md). EX's Rivals
does.

## Career options

A mod changes the career's prize money, prices and respect with a
`config/career-options.toml`: [career-options.md](career-options.md). EX's
Career Options does.

## Accessibility

A mod changes the colours that carry a meaning (good, caution, bad) and makes
the race HUD and the menus' text bigger with a `config/accessibility.toml`:
[accessibility.md](accessibility.md). EX's Easy Reading does.

## Game modes

A mode mod appears where the game offers its own: Time Trial, for one,
belongs in the custom race's race type list beside Race, Sprint, Show Off
and Solo (a mode declares where it is listed).

A mode is first of all **data**: the cars, the route, laps, opponents,
targets, the HUD window and how a result is scored. Time Trial (career has
it only as a crew challenge) is a solo race with a target time and a ghost.
The arcade races, career challenges and point-to-point variants fit the same
shape.

What data cannot express is written in **Lua** (small, embeddable, common
among modders, runs on the handheld targets). A script gets a narrow API:

- events: the countdown, the start, a lap, a split, a car finishing,
  wrong way, a collision;
- the race: cars, places, times, distances (read only);
- rules: end the race, set a result, a penalty;
- presentation: HUD text, messages, sounds.

Scripts run on the simulation's fixed step, from a fixed seed, so a race
with a script replays exactly. Other scripting languages may come later
through the same API.

## Languages

The game's text is numbered: `english.txt` and the other languages' string
tables (one UTF-16 string per line, looked up by line number) and the
windows' captions (`.eng`, `.fre`, ...). A **language pack** is a mod with
those files, its speech and its subtitles.

- **Names, not line numbers.** Each line the port uses gets a stable name
  (`hud.slow_down`), the game's number kept as an alias. Translations and
  new strings (a mode's own) are added by name and never clash. Built so
  far for the port's own words: `config/strings.toml`, a table per
  language (config/languages.toml's ids), texts by name (`display.title`,
  `controls.press_key`, `not_yet`); a language without a text takes
  English's; a mod's `strings.toml` adds or replaces texts by name
  (`assets::portText`). The flow file's messages name one with
  `port_line`. Key and button names (SPACE, PAGE UP, L1) stay as they are.
- **Windows name texts too.** `Caption @name` (and `AddItem`,
  `AddTexturedItem`) shows `strings.toml`'s text of that name instead of a
  line of the window's caption file. That is how one mod supports another
  without needing it: HUDs names its words `ex-huds.*` (a mod's names start
  with its id), and a language pack adds `[turkish] "ex-huds.lap" = "TUR"`
  to its own `strings.toml`, which does nothing without HUDs.
- **A new language** is an entry of a mod's `config/languages.toml`
  (`[[language]]` with a new `id`): `name` and `label` on the GAME page's
  LANGUAGE row; `text`, `captions` (the folder), `extension` and `messages`
  name its files, each line it lacks taken from English; `letter` whose
  speech, controls and key pictures it uses (English's unless given);
  `thousands`, `dollar-last` and `plain-dates` (no 1st, 2nd) how numbers
  and dates read. Its `strings.toml` table has the port's own texts,
  `control.<ACTION>` (and `.2`, the second direction) for the CONTROLS page,
  and, only in a language Engstrom does not have, the MODS screen's `mods.*`.
- **Letters the game's fonts lack** are listed in `letters`: accented ones
  are drawn from the font's own letters and a mark
  (`assets/graphics/letter_marks.h`), another alphabet's taken from
  `font`, a TrueType file in `ui/fonts`, at the font's height and lean.
- **Fonts beyond the game's.** The `.d8f` fonts are pictures of a fixed set
  of characters (Latin with accents, and what Patch 1.1 added for Czech,
  Polish and Russian). The port also takes TrueType/OpenType fonts,
  rendered when they are used, with a fallback chain (a font for what
  another lacks), so any script can be added. Right-to-left and complex
  scripts need text shaping (HarfBuzz): an optional part.

## Menus and HUD

The `.ui` window files already describe a screen as data (elements,
places, fonts, textures, transitions), so a restyled menu or HUD is new
window files and textures. What code decides today becomes data:

**Built (0.2.1): restyling without the game's files.** `config/ui.toml` (the
port's, then each mod's, as other config files) changes the game's windows
as they are read (`assets::patchUiWindow`):

```toml
[recolour]                       # a colour (ARGB, as the window files write it) swapped everywhere
"255 0 180 255" = "255 255 0 200"
["*".BOTTOMPANEL]                # an element in every window
Colour = "255 0 200 90"
[menu.MENU]                      # an element of one window (menu.ui)
HighFont = "255 255 0 200"       # a font's colour alone: its name kept
[menu.FRAME_LINES]
VertexColour = ["TOPLEFT 50 0 255 120", "TOPRIGHT 170 255 0 200"]  # a repeated property, whole
```

A property set replaces all of that key's lines in the element; one it
lacks is added. In each file `[recolour]` comes first, then `"*"`, then
the window's own; later mods win. A mod's PNG replaces a game texture of
the same name: `ui/textures/<name>.png` for ui.dat's `<name>.ddt`. EX's
Neon theme (green and magenta menus) is the example.

**Built (0.2.1): places, and the HUD's touch form.** Two properties of the
port's, in a mod's own window file or set by its `ui.toml`, place an
element (four numbers, fractions as the element's own box):

```toml
[hud_race.MAPBG]
Place      = "0.076 0.600 0.200 0.267"   # moved
TouchPlace = "0.286 0.658 0.200 0.267"   # where the touch form draws it
```

The race's HUD is in its touch form while touch is the device in use with
the touch keys on (docs/port/touch.md, "Races"; in the intro and the pause
too, so it does not jump as the keys hide): elements with a `TouchPlace`
move there, clear of the thumbs; the rest stay. Which side an element
keeps to past 16:9 is taken from the place it is drawn at. A place the
race's code sets (the countdown, the rival triangles) still wins; the race
map follows its element. A text element whose touch place is taller or shorter than its box
has its letters scaled by as much, so a group can shrink as a whole.

**Built (0.2.1): sharp fonts.** A window's `Font` (and `HighFont`) may
name a TrueType or OpenType font a mod ships, `"<file>@<size>"`:
`fonts/<file>.ttf` (or `.otf`) in ui.dat's folder (`ui/fonts/` in the mod),
`size` its height (ascent to descent) on a 640 x 480 screen. It is baked
at the screen's own size when the window is first drawn (again only when
the window's width changes), so it stays sharp at 4K, where the game's
font files (made for screens up to 1600 wide) are stretched. Its glyphs:
the game's languages' letters (Latin, Cyrillic) and punctuation
(`assets::bakeTrueType`). Ship only fonts whose licence lets them be
passed on (the SIL Open Font License's, with its text beside the font).

```toml
[hud_race.SPEED1]
Font = "saira-bold@20 255 255 255 255"
```

**Built (0.2.1): the HUD colour, gauges and drawn shapes.** Three more
properties let a HUD be drawn from plain shapes, sharp at any size:

- `HudColour panel|text|bright [alpha]`: the element takes the car's HUD
  colour from the garage when the race opens (the same three shades the
  game gives its own panels, readouts and needle), at `alpha` (0-255, else
  the element's own). Text takes it as its text colour.
  `text` is black for seven of the garage's eleven colours (made for the
  game's light panels): on a dark panel use `bright`, the lighter of the two.
  In split screen (`hud_split`) each player's car gives its own: an
  element with `HudSeat 2` takes player 2's, the rest player 1's.
- A meter becomes a gauge with any of `MeterArc start sweep thickness`
  (a ring filling the box: degrees, 0 up, clockwise; thickness a share of
  the radius), `MeterSegments count gap` (lit blocks; gap a share of a
  block), `MeterBackColour A R G B` (the unlit part) and
  `MeterRedFrom level A R G B` (blocks past `level` in that colour; unlit
  ones at a third of its alpha). Its `Colour` is the lit colour; a gauge
  draws no box behind it.
- A picture's corners may now make any four-sided shape (drawn in
  perspective, not as a parallelogram), which the ring segments use.

The Engstrom eXtended `HUDs` mod is built from these: four designs
(the game's own redrawn, Arc, Minimal, Dash Strip), each with a touch form,
for every race type and split screen.

- **HUD values.** The race publishes named values (`speed`, `rpm`,
  `boost`, `lap`, `position`, `split_delta`, `gap_ahead`, ...). A window
  binds an element to a value; a Lua script can work out new ones (g-force,
  a delta bar, tyre slip). The game's HUDs are the base layer's bindings.
- **Menu flow.** Which button leads where is in the front end's code
  (it compares event names). Screens and the moves
  between them become data, so a mod can add an entry, such as a mode, to
  a menu.
- **Screen shapes.** A window can come in variants for 4:3, 16:9,
  ultrawide and handheld screens, beside the game's stretched layout and
  the port's anchored one.

## Handling

The handling is the port's reference: the unmodded game stays one switch
away, and every change to it is visible.

1. **Car data.** `dynamic_<car>.txt` and the parts' values are readable
   and documented (`docs/formats/car-dynamics.md`); a mod overrides them as
   files.
2. **Global tuning.** The constants that are code today (the torque factor
   2.8, the default drag 1.55, the tyre model's shaping, the aids) move to
   one physics config whose defaults are the game's values.
3. **Other models.** A different tyre or drivetrain model is built into the
   engine and chosen by name from a profile. Scripts do not run inside the
   physics step: too slow on handhelds and harder to keep exact.

**Replays and records** carry the active mods' ids and a checksum of the
physics data, so a replay runs again as it was and a modded car's lap
times are never compared with stock ones.

## More places to mod

- **Opponents:** skill, the rubber band and mistakes: done
  ([rivals.md](rivals.md)). Later perhaps aggression and nitro.
- **Cameras:** new driving views and the field of view: done
  ([camera-views.md](camera-views.md)). Later TV-style replay cameras, and
  movement in Lua.
- **Weather and time of day:** the tracks' atmosphere files
  (`<track>_<time>_<dry|wet>.atm`) drive the lights, fog and sky, and in
  the wet the rain: bursts on and off between `Min/MaxRainOnTime` and
  `Min/MaxRainOffTime`, the road wetting from `MinRoadWetness` to
  `MaxRoadWetness` over `RoadWetnessTime` (docs/formats/track.md). A
  weather mod adds presets beside Clear and Wet (drizzle, storm, fog,
  overcast): a `[Name]` table in `config/weather.toml` naming its
  atmosphere file, its effect definitions set, the effects that follow the
  camera and its ambient sound (docs/formats/effects.md, "Weather
  presets"), listed where the game offers its weather choice.
- **Particle effects:** `mods/<mod>/effects/*.txt` in the game's
  `effectsdefs` format add effects or replace the game's by name (a
  heavier rain, more smoke); new behaviour (a snow class) would come with
  mod code later.
- **Routes:** a new route on an existing map is a `.spl` file (racing
  lines and grid). An in-game route editor would make them easy to make.
- **Free roam:** a whole district at once: done ([free-roam.md](free-roam.md)),
  offered by a mod's `config/free-roam.toml`. Later perhaps other cars, and
  districts joined, the gaps between them new roads (content of the mod's own).
- **Accessibility:** colour-blind HUD palettes, bigger text, subtitles,
  control layouts.
- **Rules:** ghosts and leaderboards for Time Trial, championships of
  several races, elimination, drift scoring: modes on the Lua API.

This list grows as the port does: each system ported is looked at for
what players could change in it.

## Mods on disk

```
mods/                     in the player's folder, beside settings.toml (the viewer: --mods DIR, --no-mods)
  load-order.toml         every mod known, in load order, each on or off (the MODS screen writes it)
  skyline-r34/
    mod.toml
    cars/...              the game's loose folders, mirrored
    scripts/...           an archive's files: scripts.dat's in scripts/
    config/...            the port's config files
  engstrom-ex/            a pack that is a mod too: its own files, and mods inside
    mod.toml
    rally/                a pack: a folder of mods and packs, to any depth
      gravel-tyres/
        mod.toml
      forest-routes/
        mod.toml
```

`mods/` is in the player's own folder on every target (where settings.toml
is: the PS5's `/data/engstrom/mods`, the Vita's `ux0:data/Engstrom/mods`,
the Switch 2's `sdmc:/switch/engstrom/mods`), never beside the program,
which a console update replaces and may not let the game write to.

A mod mirrors the install. A file in a `.dat` archive is replaced by the
same name in a folder named after the archive (`scripts/dynamic_350z.txt`
for scripts.dat's), a loose file by the same path, and the port's own files
by `config/<name>`; names match in any case. The last mod loaded wins.

A folder holding a `mod.toml` is a mod; a folder without one that has a
mod somewhere inside is a pack (a group), to any depth. A mod may hold
mods too, in its own `mods/` folder, laid out as the user folder's
`mods/` is; its other folders are its files, never looked through for
mods (`core::scanMods`, core/mod_tree.h):

```
mods/
  ex/                     a mod: mod.toml, config/, ui/... its own files
    mods/
      MenuColors/         a mod inside it (path "ex/mods/MenuColors")
      Rally/              a group
        Gravel/           a mod
```

`load-order.toml` keeps every mod it knows, first loaded first, each by
its path under `mods/` ('/' between folders, case ignored):

```toml
[[mod]]
path = "engstrom-ex"
enabled = true

[[mod]]
path = "engstrom-ex/mods/rally/gravel-tyres"
enabled = false      # switched off: it keeps its place
```

A mod the file does not name is new: it is switched on and loads after the
others (the MODS screen marks it, and its next save lists it); one marked
`experimental` is new but off. An entry
whose folder is gone is dropped. Without the file every mod but the
experimental ones loads, a pack's own before its insides, by name; a file that is not TOML is reported and
taken as no file.

`mod.toml`: `id`, `name`, `version`, `author`, `description`,
`engstrom` (the oldest Engstrom it runs on, `"0.2.1"`), `requires =
["id", ...]` (mods it needs, loaded before it) and `conflicts = ["id",
...]`. Each Engstrom version may add modding features (the changelog says
which), so a mod names the version that first has all it uses; versions
compare number by number (`core::compareVersions`). Every mod that can
load does: one for a later Engstrom, one whose manifest cannot be read,
whose requirement is not loaded, or that conflicts with one loaded before
it, is left out with that problem
(`core::resolveMods`), and the MODS screen shows it under the mod. A
requirement loaded after the mod needing it is reported. To come: reports of
two mods replacing the same file, and `.zip` mods.

**Experimental** (0.2.5): `experimental = true` in `mod.toml` is for a mod
still rough: it is installed switched off, and the player switches it on by
itself on the MODS screen (switching its pack on leaves it off; switching
the pack off takes it along). A load order that already has it on keeps it
on. An older Engstrom ignores the key. The name should say so too, as the
screen shows no other mark (EX's Free Roam is the example).

**Options** (0.2.1): a mod offers choices the player makes on the MODS
screen. Each choice is a folder, `options/<option>/<choice>/`, mirroring
the game like the mod itself and laid over the mod's own files (a choice
with no folder adds nothing); an option not chosen takes its first choice:

```toml
[[option]]
id      = "palette"
name    = "Palette"
choices = [{ id = "neon", name = "Neon" }, { id = "ice", name = "Ice" }]  # or just "neon", "ice"
```

`load-order.toml` keeps the choices with the mod (`options = { palette =
"ice" }`); a choice the mod no longer has is its first again. Options are
a mod's own: `name`s are shown as written, not translated. EX's Menu
Colors is the example (`core::ModOption`, `core::chooseOptions`).

**Built** (`core::Layers`, `core::findMods`, `core::scanMods`,
`core::GameFiles`): the layers, `load-order.toml`, packs to any depth, the
manifest with requirements and conflicts; the game and the viewer load
mods.
The check tools (replaycheck, racecheck, assetcheck) read the game as it
is.

**Engstrom eXtended (EX)**, the project's own mod pack, lives in a
repository of its own (`Engstrom-eXtended`): its top folder is the `ex`
mod, its mods in its `mods/`; a clone in `mods/ex` is a working install.

## The MODS screen

MODS on the main menu (before QUIT; the front end only, never in a race or
a career) lists `mods/` in the SOUNDTRACKS page's window (`opts_songlist`),
with the port's own ticks (`data/ui/mods.png`, drawn by
`tools/make_mod_ticks.py`): on, off (an outline), a pack with some mods on
(a bar), and a red cross for a mod switched on that will not load, its
problem in red on the line under it. A mod installed since the last visit
says NEW. The folder is read as the screen opens, never while it is up
(`play::ModsScreen`; its lists `frontend::ModList`).

- **The tree** (MODS): each level indented, guide lines to its pack.
  SELECT switches a mod and every mod inside it along with it; a pack
  that is no mod switches every mod inside (all on, or all off when they
  all are); an experimental mod is only switched on by itself. LEFT and RIGHT close and open a
  pack. Every change resolves the mods again, so a mod left out by it
  shows its problem at once. Under a mod switched on, a row per option
  (`PALETTE   < NEON >`): SELECT and RIGHT take its next choice, LEFT the
  one before; a new choice is a change like any other (DONE reads the game
  again).
- **LOAD ORDER** (SELECT2, PGDN; again for the tree): the mods holding no
  mods, numbered, first loaded first, named with the packs it is in ("Engstrom eXtended /
  Menu Colors"). SELECT picks a mod up (arrows for its tick), UP and DOWN
  carry it, SELECT puts it down. A mod that holds mods (EX) is not listed:
  its own files load just before the first mod inside it
  (`core::packsFirst`, which `core::loadOrder` applies to the file too).
- **DONE** writes `load-order.toml` (when it differs; NEW marks go) and,
  when other mods would load, reads the game again in the running program:
  the window and the device stay, everything read from files (the flow,
  texts, tables, textures, the profile's progress) is read again
  (`core::layersGeneration` for what is kept across), and it comes back on
  the main menu, never through the intro. A cold start with the same
  `load-order.toml` looks the same. **BACK** drops the changes.

No mod can change the MODS screen, the way out of a mod: its windows
and their files (the game's as installed), its `mods.*` texts (but in a
language a mod adds, which brings its own: Languages, above), its messages, the main menu's route to it and that menu's `kind` and `menu`
are the port's (`frontend::Flow::lock`; a mod's are ignored).

If the game fails to load with the mods (a mod's `frontend.toml` that is
not TOML, say), it starts again without any, and the main menu says which
mod and why. The MODS screen is still there to switch it off.

## Getting mods

**GET MODS** (a row of the tree, before DONE) lists the mods of the
catalogs: each catalog's name, then its mods with what SELECT does:
INSTALL, UPDATE TO <version>, INSTALLED (SELECT asks once more, then
removes it), YOURS (a folder of that name not installed from here: never
touched), or the Engstrom it needs. SELECT2 reads the catalogs again; BACK
stops a download and returns to the tree, which shows what was installed
(NEW, and switched on like any new mod; DONE reads the game again). Everything runs on a thread
of its own (`play::ModDownloads`); the frame loop only reads its state.

**Catalogs** are TOML files at an `https` address. The port's
`config/catalogs.toml` names **Engstrom Mods**, a repository of its own
(`Engstrom-Mods`) that holds no mods, only an entry per mod (`mods/<id>.toml`:
where its zip is, its size and SHA-256) and the `catalog.toml` its
`tools/build_catalog.py` builds from them. Anyone adds their mod with a pull
request; its checks download the zip and check it as Engstrom will. EX is
its first mod. A player adds others in their user folder's `catalogs.toml` (same form,
read after the port's). No mod can add a catalog: neither file is read
through the layers.

```toml
catalogs = ["https://example.org/engstrom/catalog.toml"]
```

A catalog (`net::parseCatalog`):

```toml
format = 1                      # a newer format is refused, not guessed at
name   = "Engstrom eXtended"

[[mod]]
id          = "ex"              # as in the mod's mod.toml
name        = "Engstrom eXtended"
version     = "0.1.0"
engstrom    = "0.2.1"           # the oldest Engstrom it runs on
author      = "The Engstrom contributors"
description = "..."
folder      = "ex"              # its folder in mods/
url         = "engstrom-ex-0.1.0.zip"   # https, or relative to the catalog
size        = 123134            # bytes
sha256      = "5d91..."
```

A zip's address names its version (a release's own, never `latest`): the
size and SHA-256 are that zip's. EX's `tools/package.py` writes the zip and
its entry for Engstrom Mods.

**Installing** (`net::ModInstaller`): the zip is downloaded into the user
folder's `mod-downloads/` (size and SHA-256 checked as it arrives), unpacked
there (`core::unpackZip`: no absolute names, no `..`, no names Windows
cannot hold, limits on size, count and ratio), its mod found (the zip's
top, or its one folder) and its `mod.toml` id checked, then swapped into
`mods/<folder>`; on any failure the installed mod is as it was. An
`engstrom-install.toml` in the folder marks it as installed from a catalog
(the catalog and version): only such folders are updated or removed, and
never through a link or junction. HTTPS is Mbed TLS over each target's
sockets, verified against `data/certs/cacert.pem` (Mozilla's roots, from
curl; `tools/update_ca_bundle.py`); the only thing sent is the request,
with the User-Agent `Engstrom`.

**The PS Vita** allows 10 folder levels below the device (`sceIoMkdir`
refuses the 11th: `0x80010016`, found 2026-12-20), and `ux0:data/Engstrom/mods/`
takes 3 of them: EX's HUD designs (`ex/mods/HUDs/options/design/<name>/ui/windows/`)
would be the 11th. So there GET MODS keeps a mod as its zip
(`net::Keep::Zip`): `mods/<folder>/mod.zip`, the marker beside it, updated
and removed as an unpacked one is. Its names and `mod.toml` are checked
before it is put in place.

**A mod in its zip** is read where it is, on every target: a folder with no
`mod.toml` that holds a `mod.zip` is the mod in it (the zip's top, or its
one folder), with its own mods and options. So a mod copied to the Vita by
hand goes in as `ux0:data/Engstrom/mods/<name>/mod.zip`. The zip's files are
a tree (`core/zip_tree.h`) that `core::scanMods` serves through
`core::storage`, as Android's chosen folder is: its list is read once, a
file is unpacked as it is read (music and movies a piece at a time), and
names match in any case. Anything reading a mod's files must therefore go
through `core::storage` (`core::GameFiles` and `core::soundFiles` do), never
`std::filesystem`. Music and movies are best stored in the zip, not
deflated (they hardly get smaller): going back in a deflated file unpacks it
from its start again, as opening an Ogg does once (its length is read at its
end). A zip that cannot be read is listed on the MODS screen
with the reason.

Folders on the Vita are made, checked and removed with the system's own
calls (`core/folders.h`): std::filesystem's `remove_all` fails there.

A `modcheck` tool, like `assetcheck`, reads a mod the way the port will and
reports what it cannot use. The format pages in `docs/formats/` are the
modding reference.

## Order of work

1. The layered file system, `mods/`, `mod.toml` and `load-order.toml`
   (built). Everything else depends
   on it.
2. Registries with ids, each as its system is worked on: parts first, then
   cars, routes, races and music.
3. The music playlist with tags and sound packs (built: "Sound packs").
4. Mode definitions and Lua, with Time Trial as the first mode.
5. glTF and PNG importers.
6. Named strings and run-time fonts; HUD values and menu flow as data; the
   physics config with the game's values as defaults; replays recording
   their mods.
