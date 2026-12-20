# Replay files (`.hdr` + `.dat`) and the attract demo

The game records a race as keyframes: every car's pose and a few
controls about four times a second. The in-race REPLAY plays that
recording back from memory ([race-hud.md](race-hud.md#the-replay)); the
same recording, written out, is a replay file pair: a header (`.hdr`)
and the keyframes (`.dat`).

**Status:** decoded (the layout below, checked against the shipped
files). The port reads them (`game::readReplayFile`, `game::sampleReplay`;
`careercheck <folder> --replay <name>` prints one) and plays the attract
demo (`play::loadAttractRace`, `game::RaceSession::playKeys`, the demo HUD
in `play::ReplayScreen`). Its camera follows the first car (the game's
opening shot is open).

## Where they are used

- **The attract demo**: `attracts\attract1` and `attracts\attract2` in the
  install (below).
- **Saved replays: not in the PC game.** The code to save a replay after
  a race ("Save replay?", english.txt line 435) and to list, load and
  delete saved ones ("DAMAGED REPLAY", line 1665) is compiled into the PC
  game, but no menu or result screen opens either: the results offer
  RETRY, REPLAY and CONTINUE, and the extras' REPLAYS item is removed when
  that menu opens. Had they been reachable, a saved replay would have been
  a folder `SAVE\R<yyyymmddhhmmss>` beside the profiles holding three plain
  files: `USERDATA` (121 bytes, its label `month/day/year hour:minutes`),
  `replay.hdr` and `replay.dat`, not packed into `juicey.dat` and with no
  checksum. `attracts\replay.hdr` in the install is byte for byte
  `attract3.hdr`: the attract files were made that way.

## `.hdr`

A 100-byte header, then the cars as they started the race. No magic,
version or checksum.

| Offset | Size | Field |
|---|---|---|
| 0x00 | 4 | the last block's index (int) |
| 0x04 | 4 | entries used in the last block |
| 0x08 | 4 | the recording's length, seconds (float) |
| 0x0c | 4 | the `.dat`'s size in bytes |
| 0x10 | 32 | the route's display name (e.g. "DOWNTOWN ANGEL CITY") |
| 0x30 | 32 | the route id (e.g. `Downtown_R1`) |
| 0x50 | 4 | time of day: 1 morning .. 4 night |
| 0x54 | 4 | weather: 1 clear, 2 wet |
| 0x58 | 1 | car count (at most 6) |
| 0x59 | 1 | the game mode when recorded (not used when playing) |
| 0x5a | 1 | race type (as the race files; a Sprint plays as a sprint) |
| 0x5b | 1 | 0 |
| 0x5c | 4 | bytes of car records that follow |
| 0x60 | 4 | laps |

Then one car record per car, in the career save's car record layout
([saves.md](saves.md), "A car record": 498 bytes with its damage grid,
242 without), as each car was at the start: its car, paint, parts,
damage and wear.

## `.dat`

Blocks of 0x1efc bytes (at most 48), linked in order:

| Offset | Size | Field |
|---|---|---|
| 0x0 | 4 | sequence number |
| 0x4 | 4 | the next block's index |
| 0x8 | 4 | a float the game never reads (0.0 in every shipped file) |
| 0xc | 240 × 33 | entries |

Reading starts at block 0, entry 0, follows the links, and ends at the
header's last block and entry count. At each keyframe time there is one
entry per car, in the cars' order; in Show Off each car's entry is
followed by a 33-byte raw entry with the move ids shown on the replay's
move list.

An entry (33 bytes):

| Offset | Size | Field | Unpacked |
|---|---|---|---|
| 0x00 | 4 | time, seconds (float) | |
| 0x04 | 4 × 2 | orientation quaternion w, x, y, z, each u16 (w first: the cars on the grid read as a turn about y) | `u / 32767 − 1` |
| 0x0c | 3 × 4 | position of the centre of gravity (floats, metres) | |
| 0x18 | 4 × 1 | the four wheels' spin | `b × 1.5686 − 100` rad/s |
| 0x1c | 1 | engine speed | `b × 10000 / 255` rpm |
| 0x1d | 1 | bits 0–1 throttle × 3; bits 2–7 the loose-part bits (always 0) | throttle: the **whole byte** / 3, held to 0..1 |
| 0x1e | 1 | bits 0–4 `(steering + 1) × 15`; bits 5–7 the car's index | `(b & 31) / 15 − 1` |
| 0x1f | 1 | bits 0–3 gear, 0x10 nitro on, 0x20 braking | |
| 0x20 | 1 | bit 7 the horn; bits 0–6 the engine sound's level × 127 | `/ 127` |

Packing rounds toward zero. Keys are taken every 0.25 s (0.14 s in Show
Off), on frame boundaries (so 0.28 s at 60 fps with the countdown's
frame), from about 4 s before the go until 5 s after the last car
finishes; each key carries its own time. The recording only runs offline.

## Playing a replay

The cars are put where the keys say; they are not driven. Each frame the
physics still steps, then each car takes its interpolated key: at normal
speed its position and orientation move 70 % of the way to it (snapped at
any other speed), then its wheel spin, steering, engine speed, throttle,
nitro, gear, brake, horn and engine sound are set. Between two keys
(`w` from 0 to 1 by time):

- position: a Catmull-Rom curve through the key before, the two keys and
  the key after (a straight line where one of those is missing);
- orientation: a spherical blend of the two keys;
- wheel spin, steering, engine speed, throttle and sound level: linear
  (a wheel spin between −5 and 5 becomes 0);
- nitro, brake and gear: the earlier key's while `w < 0.5`, then the
  later's; the horn and part bits: the earlier key's.

## The attract demo

After 100 s on the title screen ("PRESS ENTER") with no input, the game
plays a demo: `attracts\attract1`, the next time `attract2`, then 1 again,
for the session (`attract3` is never chosen). It loads like a race,
without the loading tips: the route, race type, laps, time of day and
weather from the header, the cars from its records. The replay HUD shows
only "DEMO MODE - PRESS ANY BUTTON TO EXIT" and the logo; the cars' horns
stay silent. Any button, or 80 % of the recording, ends it and goes back
to the title screen, whose idle time starts again. (Engstrom: a tap or a
click ends it too, as a phone has no button; a finger on the title
screen counts as input for its idle time; while the screen is in use the
line says "DEMO MODE - TAP THE SCREEN TO EXIT", strings.toml's
`touch.demo`.)

| File | Route | Race | Cars | Length |
|---|---|---|---|---|
| attract1 | `Downtown_R1` | 2 laps, afternoon, clear | 6 Eclipses, each painted and dressed differently | 113.7 s (ends at 90.9 s) |
| attract2 | `Speedway_R2` | 3 laps, night, clear | RX-8, Falcon, 350Z, S2000 | 122.8 s (ends at 98.2 s) |
| attract3 (unused) | `Downtown_R1` | 3 laps, morning | NSX, Viper, Corvette Z06, GT-R | 168.9 s |

`attract3`'s car records (484 bytes) and the unused `demoattract1-3`
(32-byte entries, 464-byte records, an `Engstrom_R2` route) are from older
builds; the PC game cannot read them.

The demo opens as every replay does: on the TV director's trackside
camera ahead on the line, on the first car (docs/formats/cameras.md,
"Replays").

**Open:** what the physics step adds between keys (the bodies'
velocities feed the sounds, skids and cameras).
