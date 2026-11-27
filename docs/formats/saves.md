# Profile saves (`juicey.dat`)

The game keeps each player profile in a folder of its own under
`%APPDATA%\THQ\Juiced\SAVE`; the lap records are apart, in `SAVE\HS\USERDATA`
([race-hud.md](race-hud.md#lap-records)). The port reads a profile's arcade
progress; it never writes the game's saves.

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

**Open:** the one profile seen has everything unlocked (every lock 0, both
special series open, race 1 completed), the state the game's unlock-all
cheat leaves; a fresh profile's file has not been read yet.

## The port

`assets::parseSaveSet`, `assets::parseArcadeSave`,
`assets::parseProfileName`. The game app reads the profile named by
`[game] profile` in `settings.toml`, or the only profile when there is one,
and takes its arcade progress (`game::ArcadeProgress::load`); custom race
offers the cars and routes the save has unlocked besides what the progress
unlocks (`game::ArcadeUnlocks`). A file that does not check out is left
unread (a warning in the log). What the arcade wins during a session is not
written back (no save writing yet).
