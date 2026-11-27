# Profile saves (`juicey.dat`)

The game keeps each player profile in a folder of its own under
`%APPDATA%\THQ\Juiced\SAVE`; the lap records are apart, in `SAVE\HS\USERDATA`
([race-hud.md](race-hud.md#lap-records)). The port reads the game's
profiles and writes only its own copies of them (below); it never writes
the game's saves.

## The profile folder

A folder of `SAVE` whose name starts with `P` (any case) is a profile; the
game lists at most 11. Its `USERDATA` holds a 4-byte version (a float,
1.38 in 1.1) and then the profile's name in UTF-16 with its terminating 0
(18 bytes for a six-letter name). The folder is `P` followed by the name in
the one save seen (**Open:** what builds the folder's name). The game asks
for the profile at every start (PROFILE MANAGER); it does not remember the
last one.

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

The one profile seen has everything unlocked (every lock 0, both special
series open, race 1 completed): its player used the game's unlock-all
cheat, which leaves exactly that. **Open:** a fresh profile's file has not
been read yet (its defaults are as the arcade's code sets them,
[game-modes.md](game-modes.md#series-and-progress)).

## `settings.dat`

The profile's options (the graphics are in `reg.cf1` instead,
[startup.md](startup.md)), 0x30d bytes of fields; 32-bit values unless
said:

| Offset | Contents |
|---|---|
| 0x000, 0x004, 0x008 | MUSIC, SFX, SPEECH (floats 0..1) |
| 0x00c | sound mode |
| 0x010, 0x014, 0x018 | custom race: time limit (float, minutes), laps, cars |
| 0x024 | USE STEERING WHEEL |
| 0x028, 0x02c, 0x030, 0x034 | TRACK MAP, DRIVER AID INFO, AUTO-GEARS, AUTO-GEARS (player 2) |
| 0x038, 0x03c | the race camera, players 1 and 2 |
| 0x040 | UNITS: 0 KPH |
| 0x048 | four controller action-map numbers |
| 0x058, 0x05c | custom race: the last time of day (1..4), weather (1 clear, 2 wet) |
| 0x060 | 15 bytes of text (the crew's name in the one file seen) |
| 0x151 | 16 bytes: the SOUNDTRACKS ticks (**Open:** which bit is which track) |
| 0x161 | the number of soundtracks seen |
| 0x21d | USE FORCE FEEDBACK (0x221: a second value, not decoded) |
| 0x225 | SPEED DEPENDENT STEERING, 0 = ticked (0x229: a second value) |
| 0x22d | FORCE FEEDBACK strength (a float; 0x231: a second one) |
| 0x23d | STEERING SENSITIVITY (a float; 0x241: a second one) |
| 0x289 | A.I. DIFFICULTY: 0 normal, 1 hard |
| 0x28d, 0x2cd | VOICE: the input and output devices' names (64 bytes each, 0-ended) |

The rest holds fields not decoded yet; text fields keep leftover bytes
after their 0.

## The port

`assets::parseSaveSet` / `writeSaveSet`, `assets::parseArcadeSave` /
`writeArcadeSave`, `assets::parseProfileName`; `engstrom::ProfileStore`.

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
AUTOSAVING...; the port saves as the race ends, without the notice.)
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
unread (a warning in the log). On the port's first run, with one
profile, its options start from the profile's `settings.dat` (the volumes,
the GAME and STEERING WHEEL pages, VOICE: `game::applyGameSettings`), as
the graphics do from `reg.cf1`; then the language's default units are not
applied.
