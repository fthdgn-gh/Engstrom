# Profile saves (`juicey.dat`)

The game keeps each player profile in a folder of its own under
`%APPDATA%\THQ\Juiced\SAVE`; the lap records are apart, in `SAVE\HS\USERDATA`
([race-hud.md](race-hud.md#lap-records)). The port reads the game's
profiles and writes only its own copies of them (below); it never writes
the game's saves.

## The profile folder

A folder of `SAVE` whose name starts with `P` (any case) is a profile; the
game's save code reads at most 11, and its list shows 10. Its `USERDATA`
holds a 4-byte version (a float, 1.38 in 1.1) and then the profile's name
in UTF-16 with its terminating 0 (14 bytes for a four-letter name). The
folder is `P` followed by the name, each space as `_` (a driver's name has
none). The game asks for the profile at every start (PROFILE MANAGER); it
does not remember the last one.

A new profile is written as CREATE NEW DRIVER ends
([front-end.md](front-end.md#the-profile-manager-driver)), all of it at
once: the folder, `USERDATA` and `juicey.dat`.

## `juicey.dat`: a set of sections

All values little-endian:

| Offset | Size | Contents |
|---|---|---|
| 0 | 4 | section count N |
| 4 | 4 | D: where the directory starts |
| 8 | D − 8 | the sections' data, back to back, in the directory's order |
| D | 0x84 × N | the directory: per section a 0x80-byte name (0-padded), then its size |
| D + 0x84 N | 8 | the checksum |

The checksum covers the sections' data (offset 8 to D): from
`0x5a5a5a5a5a5a5a5a`, for each byte the value turned left by one bit, then
xored with the byte. Nothing is compressed or encrypted. The game refuses a
file whose directory does not end it where the checksum begins, or whose
checksum does not match.

A profile's file holds `ArcadeUnlock.sav`, `CMSGlobal.sav` (the career),
`UIHelp.sav` and `settings.dat` (the options). The order of the directory
is not the order they are written in: find a section by its name.

## `ArcadeUnlock.sav`

32-bit values, 0 or 1:

| Part | Count | Contents |
|---|---|---|
| Per series, per race (5) | 2 × 5 × series | locked, completed |
| Car locks | 53 | by the game's car table (`config/car-table.toml`; place 0 is NONE); 1 locked |
| Location locks | 109 | by its route table (`config/record-routes.toml`; slot 0 empty); 1 locked |
| Developer series open | 1 | |
| Extreme Nitrous series open | 1 | |

The series count is not stored: (size − 656) / 40, 15 for the game's
arcade races. The series follow `arcaderaces.txt`'s order
([game-modes.md](game-modes.md#series-and-progress)).

A new profile's: the first series' races 1–4 open, race 5 and every
other race locked, nothing completed; the cars and routes of those four
races and the first series' unlock tracks unlocked (4 cars, 6 routes);
both special series closed: the arcade's fresh progress
([game-modes.md](game-modes.md#series-and-progress)). (The game's
unlock-all cheat leaves every lock 0, both special series open.)

## `UIHelp.sav`

One 32-bit value for each of 13 career screens' help (`CMSCalendar`,
`CMSCarMenu`, `CMSRespectOverview`, `CMSCrew`, `CMSMobilePhone`,
`CMSGridwalk`, `CMSRaceSetup`, `CMSCrewRaceSetup`, `CMSCalendar` again,
`CMSAtMeeting`, `instant_selcar`, `tuningmenu`, `stylingmenu`): 52 bytes,
all 0 in a new profile. **Open:** what a value means.

## `CMSGlobal.sav`

The career ([career.md](career.md)), 48,214 bytes in 1.1 when every car
keeps its damage (the game always gives a car one): a 4-byte flag (0 until
the career's intro ends at the first visit to the dealer or the workshop;
CAREER then offers CONTINUE), then the career's parts, each a run of
fixed-size fields as they are in memory, little-endian. Nothing is
length-prefixed and there is no version: text fields keep whatever follows
their 0, and fields no rule reads (unused event slots, contacts past their
count, stock slots past theirs) keep leftovers. The port reads and writes
every byte back unchanged (`game::career::readCareerSave`; checked with
`careercheck` on the game's own profiles).

| Offset | Size | Contents |
|---|---|---|
| 0x0000 | 4 | the intro-done flag |
| 0x0004 | 16 | the clock: day of the month, month counter, days since the start, the month again |
| 0x0014 | 30 × 0x84 | the events (below) |
| 0x0f8c | 8 | the date picked for an event the player hosts: day, month |
| 0x0f94 | 0x522 | the player (below) |
| 0x14b6 | varies | the garage: a count n, n car records, a dword; then 55 − n filler cars (a count, records, a dword) that the game reads and drops |
| | 0x750 | the phone's 26 contacts, 0x48 bytes each |
| | 12 | the contact count, the phone model (0..5), the "host rights explained" flag |
| | 159 × 0x40 | the dealer's stock (below) |
| | 8 | its count, the highest tier offered |
| | 58 | the advice's state |
| | 4 + 9 × 50 × 4 | the history graphs: the next sample's place, then 9 series (the player's money, the respect of crews 1..8) of 50 floats |
| | 9 × 128 + 200 | the crews (below) |
| | 4 × 56 | the crew mates (below) |

**An event** (0x84 bytes): bytes used, closed, host challenge, pink slip,
prototype, crew challenge, challenge number (0xff none), day of the month;
at 0x08 the month; 0x0c host crew, 0x0d location crew; 0x10 type (0
challenge, 2 Show Off, 3 point-to-point, 4 circuit, 5 sprint), fee, purse;
0x1c the race: bytes used, 0, parts prize; 0x20 type, team race; 0x28 most
crews, 9 bytes of crews racing, their count, drivers per crew, cars; 0x38
route id (a slot of `config/record-routes.toml`), its place in the host's
list; 0x40 laps (byte); 0x44 km (float); 0x48 three prizes; 0x54 races made,
current race, 9 bytes of crews attending; 0x60 country, make and model
criteria, class (8 any), parts prize flag, its category and part, time of
day (1..4), weather (1..2).

**The player** (0x522 bytes): money; 16 bytes not used; the crew mates'
count and 4 mate numbers; the last hosted meet type (7 at start); a value
(−1); bet prizes and race winnings totals; races judged (16-bit); 16-bit
counters: 7 wins by event type, 9 by location crew, 9 times each crew
finished behind, one more, races lost; then per car of the car table (53):
10 part unlock levels, 10 visual unlock indices, the paint unlock, the
place in the unlock table (each table whole, 530, 530, 53, 53 bytes); the
intro flag, the career-complete flag; money spent on cars and won with
them, the garage's sell value, the car collection and best car references
(and one more value between them); the rivals' skill offset (float, −0.4 at
start).

**A car record** (242 bytes, 498 with its damage): the name `<ID>_STOCK`
(64 bytes); base, metallic colours, metallic shine, pearl colour, pearl
shine, neon colour, the two HUD dial colours, decal colour, sticker colour,
rim colour, rim colour on (colours 0xAARRGGBB); 10 visual slots and 10
performance slots (bytes, −1 stock); ride height and a float; the tint × 100
(16-bit); 8 16-bit race counters; money invested and won (floats), and
twelve more values among which the brake wear, tyre wear, nitro tank and
the power (bhp, float); a "damage kept" dword and, when set, 256 bytes of
damage cells ([damage.md](damage.md)); six more values, the last the
stickers on.

**A dealer's stock car** (0x40 bytes): its place, car table index, used,
condition (0 Excellent, 1 Good, 2 Poor), drive (0 FWD, 1 RWD, 2 4WD),
mileage, power, price, two 0 values, the damage pattern of a Poor car
(1..3), 0; base, metallic and pearl colours, two shines.

**A crew** (128 bytes; the player's crew 200 more): 10 pending respect
changes (floats); the respect; the four rights; the car collection and best
car references (floats); the Show Off target (float); for the player's crew the 4
drivers' names and the 4 short names (25 bytes each); then host challenge
offered, won and lost; the pink slip offer counter; the three challenges
won; contact damage; wins at this host; two values; the side-bet stake
(float); won the last side bet; pink slips raced.

**A crew mate** (56 bytes): which crew's respect makes it join; skill,
skill limit, aggression, aggression limit, learn rate, forget rate (floats);
joined, races, wins, the month it joined, days since its last race, the
join offer counter, its slot in the player's crew.

A new career starts from the data files with some values drawn at random
(the dealer's stock, a starting car's parts, the events), so two new
profiles' sections differ. The game will not load a profile without this
section.

## `settings.dat`

The profile's options (the graphics are in `reg.cf1` instead,
[startup.md](startup.md)), 0x30d bytes of fields; 32-bit values unless
said, with a new driver's values (the game's defaults, then the player's
choices):

| Offset | Contents | New driver |
|---|---|---|
| 0x000, 0x004, 0x008 | MUSIC, SFX, SPEECH (floats 0..1) | 0.9, 0.75, 1.0 |
| 0x00c | sound mode | 1 |
| 0x010, 0x014, 0x018 | custom race: time limit (float, minutes), laps, cars | 3.0, 3, 2 |
| 0x01c | not decoded (**Open:** no reader found) | 1 |
| 0x020 | the crew's logo (0..18, the order of CREATE NEW DRIVER's choice) | as chosen |
| 0x024 | USE STEERING WHEEL | 0 |
| 0x028, 0x02c, 0x030, 0x034 | TRACK MAP, DRIVER AID INFO, AUTO-GEARS, AUTO-GEARS (player 2) | 1 each |
| 0x038, 0x03c | the race camera, players 1 and 2 | 0, 0 |
| 0x040 | UNITS: 0 KPH, 1 MPH | 1 in English, 0 in the other languages |
| 0x044 | online: the local user shown as online (0: "Offline") | 1 |
| 0x048 | four controller action-map numbers | 0 each |
| 0x058, 0x05c | custom race: the last time of day (1..4), weather (1 clear, 2 wet) | 2, 1 |
| 0x060 | the crew's name (15 bytes of text; 0-ended when shorter) | as typed |
| 0x06f, 0x0ad, 0x113 | GameSpy nick, e-mail, password (UTF-16; 0x3e, 0x66, 0x3e bytes) | empty |
| 0x151 | 16 bytes: the SOUNDTRACKS ticks (**Open:** which bit is which track) | all set |
| 0x161 | the number of soundtracks seen | not written by the game (any value acts the same while every tick is set; the port writes 25, which the first SOUNDTRACKS page writes) |
| 0x165 | online, arcade CREATE: access, the lobby name (UTF-16, 32 bytes), two values no reader reaches, LEVEL (0..7, 9999 any), MODS (0..2), COLLISION | 0, empty, 0, –, 9999, 1, 1 |
| 0x19d | online, arcade SEARCH: MIN PLAYERS, then STATUS, LEVEL, MODS, COLLISION (9999 any) | 1, 9999 × 4 |
| 0x1b1 | online, career CREATE: access, the lobby name, two values no reader reaches, TEAM RACE, the lower and upper classes, CRITERIA TYPE, CRITERIA, PINK SLIP, COLLISION | 0, empty, 0, –, 1, 7, 0, 0, 0, 0, 1 |
| 0x1f9 | online, career SEARCH: MIN PLAYERS, STATUS, TEAM RACE, the lower and upper classes, CRITERIA TYPE, CRITERIA, PINK SLIP, COLLISION | 1, 9999, 9999, 7, 0, 9999, 9999, 0, 9999 |
| 0x21d | USE FORCE FEEDBACK (0x221: split screen's player 2, [split-screen.md](split-screen.md#input-and-options)) | 1, 1 |
| 0x225 | SPEED DEPENDENT STEERING, 0 = ticked (0x229: player 2's, read for their car with USE STEERING WHEEL on; no page sets it) | 0, 0 |
| 0x22d | FORCE FEEDBACK strength (a float; 0x231: split screen's player 2) | 0.5, 0.5 |
| 0x235 | two values not decoded (**Open:** no reader found) | 1, 1 |
| 0x23d | STEERING SENSITIVITY (a float; 0x241: player 2's, shaping their pad's or wheel's steering; no page sets it) | 0.5, 0.5 |
| 0x245 | the crew's car scheme, 17 values: base, metallic, pearlescent colours, metallic and pearlescent shine (floats), the dials' two colours, tint (float 0..1), sponsor decals shown, their colour, the decal, its colour, rim colour, rim coloured, rim, neon, its colour (docs/formats/career.md, "The crew's scheme") | white, black, white, 0.5, 0.1, −1, −1, 0.0, 0, −1, −1, −1, −1, 0, −1, −1, −1 |
| 0x289 | A.I. DIFFICULTY: 0 normal, 1 hard | 0 |
| 0x28d, 0x2cd | VOICE: the input and output devices' names (64 bytes each, 0-ended) | "none", "none" |

The game's reader checks nothing. Text fields keep leftover bytes after
their 0, and so do the two lobby values marked – (the game's new driver
leaves them as memory held them); the port writes 0 there. The scheme's
first five values come from a profile's construction only, so a driver
the game makes after another profile was loaded in the same session
takes that profile's colours and shines.

## The port

`assets::parseSaveSet` / `writeSaveSet`, `assets::parseArcadeSave` /
`writeArcadeSave`, `assets::parseProfileName` / `writeProfileName`,
`assets::profileFolderName`; `engstrom::ProfileStore`.

Profiles are read from the port's own copy when there is one
(`profiles\P<name>` in its settings folder), else from the game's folder;
they are written only to the copy, made from the game's `juicey.dat` and
`USERDATA` the first time. The copy is in the game's own format: written
back unchanged it is the same file, byte for byte, so it can be put back
in the game's folder. After each arcade race the progress goes into the
chosen profile's copy (`ArcadeUnlock.sav`, the other sections as they
were): each race's locked and completed, the special series, and the
cars and routes unlocked (the save's and the progress's; nothing is locked
again). (The game autosaves on the race list after a win, showing
AUTOSAVING... over the series or race list as it next opens: 7 frames at
30 fps in a capture, the time its save took. The port writes the save as
the race ends, so a win is kept whatever happens on the way back, and shows
the notice as the list opens, for as long as the game's: the `autosave`
window's `notice` in config/frontend.toml.)
The lap records go the same way: the port's copy of `SAVE\HS\USERDATA` in
`profiles\HS`, written when a race sets a new one
([race-hud.md](race-hud.md#lap-records)).
 The profile manager lists the profiles and
reads the one chosen ([front-end.md](front-end.md#the-profile-manager-driver));
at start the game app reads the profile named by `[game] profile` in
`settings.toml` (the last chosen), or the only profile when there is one,
and takes its arcade progress (`game::ArcadeProgress::load`); custom race
offers the cars and routes the save has unlocked besides what the progress
unlocks (`game::ArcadeUnlocks`). A file that does not check out is left
unread (a warning in the log).

CREATE NEW DRIVER makes the profile in the port's folder
(`profiles\P<name>`): `USERDATA`, and a `juicey.dat` with the new
profile's `ArcadeUnlock.sav` and `UIHelp.sav` (byte for byte the game's
for a new profile), a `CMSGlobal.sav` made as the game's driver save
makes one (a new career, its draws the port's, its intro flag 0, the
phone chosen: enough, as the game's reader checks nothing and CAREER on a
profile whose flag is 0 resets the whole career before it is used,
keeping only the phone's model) and a `settings.dat` with a new driver's
values (above; the game's own for every byte it reads), so the game loads
it as one of its own. Profiles Engstrom made before then have no
`settings.dat`; their crew's name, logo and scheme are read from the
`profile.toml` beside them.
The new profile is then the one in use. DELETE removes the port's copy;
a profile of the game's (the copy's source or the profile itself) is
hidden from the port's list (`profiles\hidden.toml`), its files left as
they are. On the port's first run, with one
profile, its options start from the profile's `settings.dat` (the volumes,
the GAME and STEERING WHEEL pages, VOICE: `game::applyGameSettings`), as
the graphics do from `reg.cf1`; then the language's default units are not
applied.

The driver's options are theirs, as in the game: when a driver is taken
up (and at start, for the one in use) the port takes the volumes, the
GAME and STEERING WHEEL pages and VOICE from their `settings.dat`, and
whenever the options are saved (leaving OPTIONS, a race's pause) it
writes any that changed back into it (`game::storeGameSettings`: the
same fields, every other byte kept), in the port's copy. A profile of the
game's is copied only when an option of theirs changes. `settings.toml`
keeps the rest (the graphics, the display, the language) and the last
driver's options, for when no profile is in use.

### `engstrom.dat`

What a profile needs that the game's `juicey.dat` has no place for (the
port's own options and state) goes into `engstrom.dat` beside it, in the
port's copy only (`ProfileStore::readOwn` / `writeOwn`). It is
`juicey.dat`'s container (the section count, the data, the directory of
0x80-byte names and sizes, the checksum; above), so the same code reads
both; the game never opens it, so a copy put back in the game's folder
still loads there. Each section begins with its own 32-bit version
(little-endian), so a later port can read an older one; a section the
port does not know is kept as it is. A file that does not check out is
set aside as `engstrom.dat.unreadable` before a new one is written, so
its sections are never written over.

Only what `settings.dat` has no place for goes here; what it keeps (the
wheel, force feedback and steering options, the controller action-map
numbers) stays there. The sections:

**`Controls`** (`input::writeControlsSection` / `parseControlsSection`):
the driver's controls from the CONTROLS page. Little-endian; a text is its
length (32 bits) and its bytes (UTF-8):

| Field | Contents |
|---|---|
| version | 2 (1, without the last field, is still read) |
| preset | text: `classic`, `modern`, `custom`, ... (config/controls.toml `presets`) |
| CUSTOM kept | byte: 1 when the driver has CUSTOM bindings |
| maps | count, then per map: its name (`DRIVER1`, `UI`, ...), its bindings' count and each binding, then the actions it leaves unbound (count, names) |
| a binding | the action (text), analogue (byte), the control and the second control of a pair by name (texts: `KEY_A`, `GAMEPAD_A`, `AXIS_RZ`, `BUTTON_5`; empty: none), sign (32 bits: +1 / −1 half an axis, 0 all of it), dead zone, saturation (floats), one-shot (byte), attack, decay (floats) |
| HOLD BRAKE TO REVERSE | byte (version 2): 0 no, 1 yes, 2 as the preset has it |

Controls are kept by name, so a profile reads the same on every system
and build. A driver with no `Controls` section, or no driver in use,
drives with the machine's (`settings.toml`'s preset and `controls.toml`);
the first DONE on the CONTROLS page with a driver in use writes the
section, starting from those (`play::PlayerControls`).

**`AddedCars`** (`game::career::writeAddedCars` / `readAddedCars`): the
career's data for the cars added after the game's 53 ("Added cars",
below), by car id, so the added cars can change between sessions.
Little-endian: the version (1), the number of cars, then per car its
number when saved (32 bits), its id (length, 32 bits, and its bytes), its
10 part and 10 visual unlock levels, its paint level and its unlock
place (a byte each). Read first; the dealer's cars and the events' models
past 52 are renumbered by it.

**`Controls2`**: split screen's player 2's controls in player 1's profile,
the same layout as `Controls`, written by player 2's CONTROLS page (their
pause menu's OPTIONS). Without it, or with no driver in use, player 2
drives with `settings.toml`'s `[player-2]` preset and `controls-2.toml`.

**`ChallengeSeries`** (`game::writeChallengeSection` / `readChallengeSection`): the Challenge Series' wins
([../port/challenge-series.md](../port/challenge-series.md)). Little-endian:
the version (1), the number of wins, then each one's id (length, 32 bits, and
its bytes), such as `time-trial-1/3`.

**`ArcadeSeries`**: the same for the mods' arcade series
([../port/arcade-series.md](../port/arcade-series.md)).

## Added cars

`CMSGlobal.sav` keeps four tables per car of the game's car table (the
part, visual and paint unlock levels and the unlock place, 53 each), so a
car added by the modding tools (docs/formats/career.md, "Added cars") has
no place in it. The port keeps theirs in two places, and writes both only
when the install has such cars:

- `J1CustomCars.sav`, a section J1CustomCars (the original game's car
  plugin) adds to `juicey.dat`; the game without the plugin passes over a
  section it does not know. As the plugin documents it (little-endian):
  the magic `J1CC` (0x4343314A), the version (1), the number of cars, the
  data's size and its CRC-32 (the common one, zlib's), 32 bits each; then
  every car's 10 part levels, every car's 10 visual levels, every car's
  paint level, every car's unlock place, for the cars 53 on. It writes 74
  cars; the port writes 74 too (those the install has no car for as a new
  career has them) and reads up to 256. One that does not check out
  (magic, version, size, CRC) is passed over: the cars keep a new
  career's values, as the plugin does. OPEN: checked against the
  plugin's documentation and source only, not a profile it wrote.
- `AddedCars` in `engstrom.dat` (above): every added car by its id.

A car with neither starts as in a new career (no levels, then its first
nine unlock steps).

`J1CustomCarsGearbox.sav`, the plugin's other section: the gearbox
variants (career.md, "Added cars") of the garage's cars. Little-endian:
the magic `J1GB` (0x4247314A), the version (1), the number of records and
their CRC-32, 32 bits each; then per garage car with a variant fitted or
bought, 36 bytes: its garage place (16 bits), the fitted variant (0 its
own gearbox), the bought ones (bit n − 1 for variant n) and its record's
name (32 bytes, zero-padded). A record whose place holds a car of another
name is dropped. The port writes it once a garage car has a variant, and
again (emptied) when the profile had one. OPEN as `J1CustomCars.sav`.

