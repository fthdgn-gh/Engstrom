# Audio banks

Every folder under `audio/` holds one bank: `<bank>.cfg` (text), `<bank>.dat`
(index, and for sampled banks the audio itself) and, for streamed banks,
`<bank>.dsb`. Car folders also have `<car>.rev` and `<car>.vol`
(**Open:** format).

Readers: `assets::parseAudioBank` and `tools/audiobank.py`.
**Status:** all 118 banks parse in both (647 samples, 2,745 stream entries;
`assetcheck` checks them). Sampled output matches jTommy's
`JuicedUnAudioDAT` byte for byte; that tool does not handle streamed banks.

## Bank kinds

| Kind | Examples | Audio lives in | How to tell |
|---|---|---|---|
| Sampled | `3d`, `cars/*`, `ui`, `cruise` | PCM inside `<bank>.dat` | no `<bank>.dsb` next to it |
| Streamed | `music`, `speech/*` | `<bank>.dsb`, a single ASF/WMA file | `<bank>.dsb` exists |

The `.cfg` file declares entries with `declare_sample` (sampled) or
`declare_stream` (streamed), in the same order as the records.

## `<bank>.dat`

```
uint32 recordCount
Record records[recordCount]     // 164 bytes each
...                             // sampled: PCM data
```

### Record (164 bytes)

| Offset | Type | Sampled bank | Music bank | Speech bank |
|---|---|---|---|---|
| 0 | 4 bytes | uint32 PCM byte count | uint32 duration (s) | float32 duration (s) |
| 4 | uint32 | 18 (format size) | 18 | 18 |
| 8 | 18 bytes | `WAVEFORMATEX` (PCM, mono, 16-bit) | `"wmax"` + `0xA1` fill | `WAVEFORMATEX` |
| 26 | 110 bytes | unused (`0xCC`) | unused | unused |
| 136 | uint32 | absolute file offset of the PCM | end of record table | end of record table |
| 140 | 4 bytes | unused (`0xCC`) | unused | unused |
| 144 | 4 bytes | running total + 18 (**Open:** use) | uint32 start (s) | float32 start (s) |
| 148 | char[16] | name, NUL-padded | name | name |

The `0xCC` fill is uninitialised memory from the original build tool.

Sample rates seen: 8,000–24,000 Hz, mono 16-bit PCM; one exception, the
menu music `ui/music1` (44,100 Hz stereo, 9.7 s).

### Race speech banks

`speech/race?/race?.dat` carry 17,220 extra bytes after the record table,
starting with another record-like header. **Open:** what they are and who
reads them.

## `<bank>.dsb` (streamed)

A single ASF container with WMA audio covering every entry in the bank. Entry
*k* plays from `start` for `duration` seconds. The game opens it through DirectShow (`AddSourceFilter`, pin `Output`
or `Raw Audio 0`) and seeks with `IMediaSeeking` in
`TIME_FORMAT_MEDIA_TIME`. Both banks are WMA 2 (`wmav2`): the music
44,100 Hz stereo at 128 kb/s, 25 entries over 108 minutes, each starting in
silence; the speech mono at 48 kb/s. The port decodes an entry's stretch
with FFmpeg (`video::decodeAudio`: seek a second early, then trim by the
blocks' timestamps; an ASF packet's blocks share one, so blocks follow on
from the last and a timestamp only moves one forward). `soundcheck
<juiced> music track01` plays one; `--wav` saves it.

## Speech

`audio/speech/race<l>` (the race, 233 lines) and `audio/speech/ui<l>` (the
front end, 310 lines) are streamed banks, `<l>` the language's letter
(`e`, `f`, `g`, `i`, `s`; Czech, Polish and Russian have none). The UI bank:
8 leaders × 33 (`ldr_<leader>_01..22`, `re_<leader>_01..08`,
`_GainRespect`, `_LoseRespect`, `_Damage`; the leaders T.K., Biggi, Sue Yen,
Maria, Jack, Melody, Poppa, Carlos), 6 crew voices × 6, then the
narrator's lines (`narrAC` … `narrDemo`). Played: the phone's calls and
the city map's narration ([career.md](career.md)), at the SPEECH volume.

### Race speech

Only in career races (arcade and custom races are silent; there is no
announcer). The race bank: 8 leaders × 16 (`ir_<NAME>_01..16`, entry (crew
− 1) × 16 + line), then three crew voices × 35 from entry 128
(`crw_bigg`, `crw_suez`, `crw_dizz`: Vito, Amber, Chief by crew-mate
number; entry 128 + 35 × voice + line); only the `.dat`'s count of
records (the bytes after are an older table's).

- **Who**: each of the player's crew mates in the race, and the rival
  leader of the side bet or pink slip agreed (T.K. in the intro); none in
  a watched race or with no bet. One line at a time: while a line waits
  or plays nobody is asked (their cooldowns and timers stand still); then
  the rival first, then the mates in grid order, the first with a line
  speaking. Each speaker: a cooldown of 5 s at the start, 2 s after a
  line; nothing before the countdown ends, nothing in replays; a restart
  starts them all again.
- **A crew mate**, its checks in order (a firing check sets the cooldown,
  so the first wins): its driver mode changed (the first change after the
  start swallowed; to attacking, easing off, steady); its place changed
  after the start (a gain, a loss, now last; passing the player instead
  says so with no cooldown, the place seen again); a new lap, its finish
  (first or not; then it is done); its nitro button (again after 5 s); out
  of nitro (once, no cooldown); spun out or facing over 126° off its line
  (again after 20 s); blocked (the meter over 0.5); tailgated (over 2) or
  its driver-mode meter over 1.9; a knock by a car ahead or level going
  over 5 m/s, or against anything else (soft up to 0.5 of damage, hard
  above; spoken once); its steering damaged (once, whatever the cooldown).
  The player's spin has a line the game never reaches (its flag is not set
  for the player's car).
- **The rival**, from its first crossing: when it passes the player or the
  player passes it (its first change swallowed), and at its finish
  (whether it beat the player).
- **Playing**: 0.3 s after the queue, at the SPEECH volume, not placed;
  from the queue to its end the effects and the soundtrack are at half.
  SPEECH at 0: nothing is queued.

Which line for what: `config/speech.toml`. Variants: the game's `rand()`
(the port's own draws). Port: `game::CrewSpeech`, `play::RaceSpeech` (its
own mixer and output). **Open:** the timers for the nitro and tailgated
lines start at whatever memory held (the port: 0); whether a hosted,
challenge or Show Off event has a speaking rival; the lines' words.

## The soundtrack

The music bank (`audio/music`, loose files) has 25 tracks; `music.cfg`'s
`displayname` is each one's title ("Artist - Title", the SOUNDTRACKS
page's). The player is made once per run, so its place carries over from
race to race:

- **Playlist**: the ticked tracks (SOUNDTRACKS; all by default, new ones
  ticked) shuffled; each start takes the next, wrapping round without a new
  shuffle. With none ticked there is no soundtrack. It is rebuilt when the
  ticks change (or a profile loads); the place in it is kept.
- **A race** starts the next track as it has loaded (before the intro), at
  the MUSIC volume alone (not × SFX). A track at its end: the next in the
  same frame, no cross-fade. The pause menu and the restarts hold the track
  and go on with it; leaving the race stops it, and the menu loop
  (`ui/music1`) comes back.
- In Show Off with SFX above 0.5 the soundtrack's volume is MUSIC × the
  crowd's level; a speech line ducks it to half 0.3 s before the line.
- The front end plays `music1`; a car's menu in the workshop (the game's
  car select; a car needing no repair) fades it out (6 % of the way a
  1/60 s frame, the loop playing on silent) into the next soundtrack
  song, and fades it back in on leaving; the dyno does the same with the
  soundtrack at a quarter, and SOUNDTRACKS' AUDITION TRACK plays one
  from its start, cross-faded with `music1` at 3.15 a second.

Port: `play::MusicPlayer` (decodes a track on a worker thread; its own
mixer and output), races through `TrackSession::Config::music`; the
unticked tracks are `soundtracks-off` in `settings.toml`; the SOUNDTRACKS
page is `play::SoundtrackScreen`; the workshop's song (the career's car
select, [career.md](career.md)) is the front end's; Show Off dips it
during the crowd's cheers and boos ([game-modes.md](game-modes.md#show-off)).
The game's shuffle seed is open.

## Engine sound tables (`<car>.rev`, `<car>.vol`)

Read from `audio/cars/<car>/` as raw little-endian floats,
three blocks of N rows each, N the engine bank's bands: idle, then low,
mid and high (N = 4) or low and high (N = 3; the loader also tries a `min`
band, which no bank has). `assets::parseEngineSoundTables`.

- `.rev`: per row {low, high, recorded rpm}. The loader turns the recorded
  rpm into 48000 / rpm.
- `.vol`: per row a curve of four points, {v0..v3, x0..x3}, linear between
  them (x clamped to its range; on a step the left value).
   rebuilds the x points from `.rev` (each band fades in from its
  low to the middle of the overlap with the band below, out from the middle
  of the overlap with the band above to its high); every shipping bank
  already holds exactly those values.

| Block | `.rev` | `.vol` | Used for |
|---|---|---|---|
| 0 | each band's rpm range and recorded rpm | each band's volume over rpm | the volume and pitch of both sets |
| 1 | the throttle-off set's | the same | nothing: loaded, never read (off samples are pitched with the on set's recorded rpm) |
| 2 | rows 0/1 throttle ranges ×10000 | row 0 the off set's gain, row 1 the on set's, over throttle ×10000; row 2's first value the transmission whine's gain (0: 0.64) | the on/off blend |

A `b` is appended to the bank's name (`206b`) when an aftermarket part sits
in one of the car's part slots (probably the exhaust); the port has no parts yet.

## Engine sound

Per car per frame (`game::EngineSound`):

- **Samples:** idle (shared by both sets) and an on and an off sample per
  band; all loop all the time from their start (each buffer plays from 0), silence is volume 0.
- **Master:** 1.0 for the player's car, 1.5 for the others.
- **Sound throttle:** the pedal after ASR (eased at 2/s while ASR acts and
  the gap is over 0.5), plus the downshift blip: after a downshift with
  the throttle off, while the revs climb it grows by 0.5 × the gear index
  a frame up to 1.25, then holds 1.25 and decays at 0.5/s.
- **On/off blend**: a throttle s chasing the sound throttle,
  clamped to [0.4, 1], rising at 4 × the gap a second and dropping at once.
  While pulling away (clutch slipping) the target is clutch × 0.25 +
  0.25 × target (under a condition read as "before the start"). The off
  and on gains are block 2's curves at s × 10000. Other cars switch: off
  gain over 0.5 mutes the on set, else the off set is muted.
- **Band weights**: at last frame's rpm, the first band whose
  range's high is above it and the next one sound, at their block 0
  curves; above every band the top one at its plateau.
- **Volumes:** idle = weight × master; on = weight × master × on gain; off
  = weight × master × off gain.
- **Pitch**: rpm (+20 while the nitro fires), plus the shift
  dip, clamped to [the torque curve's first rpm, its last + 500], times
  48000 / the band's recorded rpm. The dip: when the clutch stops slipping
  (and no downshift is pending), after 0.15 s the pitch falls at 8000 rpm/s
  to (1.5–2.5) × (PowerRangeMax − PowerRangeMin) / −200, recovers at
  1000 rpm/s, and bounces once more at (0.5–1) × that unless in top gear.

## Sound blocks

A bank's `.cfg` lists its sounds in `[BeginSS]` ... `[EndSS]` blocks:
`name` (what the game asks for), `type`, `sample` (the sample it plays),
`instances` (how many can play at once), and `trigger loop` for a sound
that loops (the menu music `ui/music1`; in the `ui` bank `Dial` and `No`
carry it too, though the front end plays its sounds once each).
The front end's bank `audio/ui/ui` holds `select` (a menu move), `click`
(a choice), `Swoosh` (a menu row sliding in), `No`, `warning`, `speech`,
the phone's `RingIn`, `RingOut`, `Dial`, and six car horns.

## Car sounds

The rest of a car's sounds (`game::CarSounds`), from the `3d` bank, by the
names its `.cfg` gives them (`[BeginSS] name ... sample ...`; e.g. `gearup`
plays `gear_in`, `sand` plays `gravel1`; `assets::parseBankSounds`):

- **Transmission whine** (`trans_on`/`trans_off`; the player's
  car only): from the rear wheels' mean spin ω, level = 0.25 × gain ×
  clamp(|ω| − 40, 0, 5) / 10 (gain from `.vol` block 2, row 2, 0 → 0.64;
  doubled reversing), times the engine's on or off gain and master; pitch
  48000 + 250 |ω|. At most 0.08.
- **Turbo** (if fitted): `turbowhine` (the player's) at pitch 22000 +
  110000 × min(boost², 0.8), volume min(0.15 × boost, 0.05) × master;
  boost spools over the first tenth of the power band, then follows the
  revs to PowerRangeMax ([car-dynamics.md](car-dynamics.md), "Upgrades", turbo spool). Blow-off (any car) when the sound
  throttle drops to 0 or on an upshift, with boost over 0.5, once until the
  throttle passes 0.2 again: `dumpmed` below 0.85, else `dump<n>` (n from
  the turbo's level), volume master × 0.64, pitch 48000 ± 1000.
- **Nitro** (if fitted): `nitrostart`, `nitroloop` 0.2 s later; both stop
  when it stops; +20 rpm on the engine's pitch.
- **Gear clunks** (the player's): `gearup`, `geardown`.
- **Exhaust pops** (the player's, with an exhaust above the second level):
  `splutter1` or `2` (`splutter3` is never played) when lifting off above
  3000 rpm, one time in five.
- **Road noise** (every car): `tarmacdry` (in wet races the
  `wet` bank's `tarmac`), switched to `sand` while any wheel is on sand or
  grass (collision surface types 1 and 2); volume = speed / 37 m/s × 1.2
  (tarmac) or × 2.0 (sand).

**Horn** (made with the car's sounds): `carhorn<n>` of the 3d bank (six), n from the
car's record (where it comes from is not decoded; the
port plays `carhorn1`). It loops at volume 1 while the car sounds it,
distance 1300 (Dmin 2600 cm) and rolloff 1 × 1 for every car; priority 200
on the player's car. The player sounds it with `DRIVER_HORN` (control flag
0x40); an opponent while it is held up or swerving
([opponents.md](opponents.md#horn)).

**Start airhorn** (by the race's start count): `hk_airhorn` (3d bank)
on the pole position each time the start timer drops below the counts left
(3, 2, 1: pitch 44000) and when it runs out (the go: 55000), volume 2,
rolloff 1e-5 (so only DirectSound3D's falloff), Doppler 0; a new one stops
the one before.

Parts pick the sounds (`game::RaceAudio`): with an exhaust fitted the
engine bank's `b` version plays, an exhaust above Sports pops, the turbo's
level + 1 (up to 4) picks `dump<n>`, and the horn part `carhorn<n>`
([car-dynamics.md](car-dynamics.md#upgrades)).

### Effect sounds

Skids, scrapes and crashes are the sounds of particle effects
(`effectsdefs_com.txt`, plus `effectsdefs_dry.txt` or `_wet.txt`); which
effect a wheel makes on which ground comes from `surfaceeffects.txt` (grass
uses the sand line). An effect gets an amount each frame: its sound is silent up to `SOUND_TRIGGER_LEVEL` (STL) and
then `clamp((amount/scale − STL)/(1 − STL) + SOUND_MIN_VOL, 0, 1) ×
SOUND_VOLUME`; a loop is started then and never stopped there (it sits at
volume 0). A one-shot picks its
`SOUND_EFFECT` line by the amount (`trunc((n − 1)·amount)`), then one of the
line's consecutive sounds at random (`colsmall 2`: `colsmall` or
`colsmall2`). The rolloff is `SOUND_ROLLOFF` × the default 5.
`SOUND_PITCHMUL` is never read, and `chassis_sparks`' misspelt
`SOUND_ROLOFF` leaves its rolloff at the default 0.001.

**Per wheel** (each frame, with the wheels' ground contacts), on ground level
enough (the contact normal's up > 0.5), from the contact point's speed V
(m/s), the tyre's slip velocity S (m/s) and its load Fz (N):

```
A = 30·S/√V, 0 below 100 on tarmac (10 off it);  B = 40·S/V, 0 below 100
lateral = V > 4 ? clamp(|S.x|/V, 0, 1) : 0
spin  ← 0.5·spin  + 0.5·clamp(Fz·(B − 4)/20000 · 10/((V − 8)² + 10))   (0 below 0.15 m/s)
slide ← 0.3·slide + 0.7·clamp(Fz·(V/80)·(A − 2)/30000 − spin)        (0 below 1 m/s)
```

The car keeps the four wheels' averages and maxima; the
opponents' nitro reads the average slide.

**The skid**: one loop per car,
`skid_road_dry`, `wetskid` in the wet, `skid_gravel` off tarmac. Its amount
is 4·lateral + slide + spin of the wheel skidding most; STL 0.1; pitch
200·speed + 30000 + a random offset of ±4000, drawn again on a new surface
and when a wheel leaves the ground; Dmin 10 m, rolloff 1 × 5. In the dry the
wheels' own skid effects are smoke only; in the wet each wheel's
`wet_Tarmac` plays `wetroad` by speed (`game::RaceAudio`).

**Knocks** (from the car's rigid body contacts; bottoming out does not
count): the impulse I is twice the car's change of velocity in a frame,
cm/s (four times when the frame's last rigid contact is against another
car); below 50 nothing happens ([damage.md](damage.md), "Knocks").

- Crash: `chassis_flakes`, amount 0.0004·I: `colsmall` below I 1250,
  `colmedium` below 2500, `colbig` above, each at random of its two; full
  volume above amount 0.1, silent below; one at a time per car, at the hit;
  Dmin 16 m, rolloff 0.1 × 5, group 3. None while the car's crash sparks
  (`explode_sparks`) burst: the burst holds off the crash, so there is one
  crash sound per burst (effects.md, "Sparks").
- Scrape: `chassis_sparks`' `scrape_metal` loop, level = the most of
  0.04·S (S the speed, against the other car's) since it decays 5 a second;
  STL 0.3 (silent below 7.5 m/s, full from 25 m/s); pitch 200·S + 30000;
  Dmin 2 m; stopped when the level reaches 0.

**The crunch**: the player's car only, a wheel's suspension jumping 8.5 cm
in a frame plays `suspcrunch1` (the game's index `trunc(0.04·3)` never
reaches 2 or 3), volume 0.7, Dmin 7 m, one per wheel at a time.

The port: `game::CarEffects` (per simulation step: the game's per-frame
smoothing at 60 a second, GUESS on its rate) and `game::RaceAudio`.

**The wet road** (wet races): each wheel on wet tarmac plays `wet_Tarmac`'s
`wetroad` loop by speed, not slip: amount (0.05 + puddle) × 0.04 × the
road's wetness × speed (m/s) over the skid scale 0.4, volume 0.3 × that
(Dmin 10 m, rolloff 1 × 5). The puddle map (the `.pqh` file, [track.md](track.md#byte-maps-pqh-sqh)) is sampled under each wheel
(`TrackModel::puddles`).

**The rain** (with the race camera): a `rain` loop on the camera in
wet races, its volume easing 0.2 a frame towards the rain's intensity
(`game::Weather`, [track.md](track.md)) times 1 − min(h / 10 m, 1), h the
camera's height above the topmost surface under it (a ground
query down from y = 1e6; where it misses, the last
height stays), group 0 (0.25). Under cover (a tunnel,
[track.md](track.md#tunnels-and-reverb-zones)) it eases to 0.

The ambient aircraft (`effect_Helisound`, `effect_Jetsound`,
`effect_bisound` nodes on the moving objects of some tracks): a loop each at
the node, always at its SOUND_VOLUME (1), Dmin 2 × SOUND_MINDIST and
R = SOUND_ROLLOFF × 5 (heli 40 m / 0.5, jet 50 m / 0.5, biplane 80 m / 1.5),
Doppler 1, the effects group (`game::RaceAudio::addTrackSound`).

## Playing it

The game's audio layer (the port: `game::RaceAudio`):

- **Pitch:** 48000 plays a sample as recorded; the playback rate is capped
  at 48000 Hz, so the 24 kHz engine samples play at most at twice their
  recorded rpm.
- **Volume:** V × Dmin / ((d − Dmin) × R + Dmin), d the distance to the
  listener clamped to [Dmin, 100000 cm], clipped to [0, 1], times the
  voice's group volume, the options' effects volume and DirectSound3D's
  own attenuation (below). Engines: the player's car Dmin 2000 cm, R 0.75,
  group 1.0; others Dmin 2000 cm, R 1.5, group 0.95. The effects volume
  defaults to 0.75 (read from the running game, with music 0.9 and speech
  1.0; group volumes 0.25, 1.0, 0.95, 1.0). Each sound's distance and
  rolloff (×1.0 for the player's car, ×2.0 for the others): engine 1000
  and 0.75 for every car (the game's switch for a non-local engine would set 350, but a read
  of a running race shows 1000 on all the other cars: it is not called for
  them),
  transmission 350 / 0.75, turbo 250 / 0.75, blow-off 500 / 0.75, gears
  75 / 0.75, nitro 200 / 0.75, pops 150 / 0.07 (Dmin twice the distance).
  Road noise: 450 (Dmin 900), rolloff 0.1 × the default 5.0, only on the
  player's car (a read of a running race: the others' voices never start); its volume group is not
  decoded (taken as the car's).
- **DirectSound3D attenuation:** every race bank is a 3D bank
  (`banktype 3`), and DirectSound3D attenuates each voice once more. The
  game sets the buffers' min distance to a global that is never written
  (so 0.0), which DirectSound rejects, so it stays 1; the
  listener's rolloff is 0.001, distances in cm. A loopback
  measurement on Windows 11 (a 3D tone at 4.5–500 m) gives
  min / (min + rolloff × (d − min)) within 0.3 dB: about 1000 / (1000 + d),
  −6 dB at 10 m.
- **Voice limit:** the game's voice manager gives DirectSound
  buffers to the 32 voices with the highest level × priority (level: the
  distance volume above, clipped to 1; priority 200 for the player's
  car's sounds, 1 for the others', 0.75 for the others' horns). The rest,
  and any voice at a level of 0.01 or less, are silent. In a running race 12–28 voices hold buffers, so the limit
  does not bite. Whether a dropped
  voice's old buffer plays on until it is reused is not decoded (the port
  silences it).
- **Level check:** the race-45 grid in the port gives 0.18–0.25 RMS; a
  capture of the original's quick-race grid gives ≈ 0.19 (its level
  checked against the menu music).
- **Where from:** the emitter is 0.9 m above the car; the listener is the
  camera, not the car. The port
  pans by direction with DirectSound's pan law (the far side turned down by
  1 − |pan|).
- **Doppler** (ported). The game does it by hand for 3D voices,
  not through DirectSound3D (it
  never sets a velocity): with the emitter's listener-space position r and
  its change since the last update Δr (cm a frame, so it
  depends on the frame rate; 0 on the first update),
  x = clamp(f · (r · Δr) / (3430 · |r|), −0.3, 0.3) and the frequency becomes
  trunc(Hz / (1 + x)), then clamped to [min, 48000] Hz like any other.
  Moving away (r · Δr > 0) lowers the pitch. f is the emitter's Doppler factor,
  read from the running game in a quick race: **2.0 on every car
  sound** (engine, transmission, turbo, gears, nitro, road, horn) and **0 on
  the two turbo dumps**; effect sounds take their `SOUND_DOPPLER` (1 for the
  skids and aircraft, 0 for the rest). The port takes Δr over a 1/60 s
  frame whatever its frame rate (a choice: the game's effect is weaker at a
  higher frame rate).

The port rounds off the final mix's peaks above 0.8 instead of clipping
(its own choice: the game left summing to DirectSound). With the DirectSound3D
stage and the voice limit, the grid's level matches a capture of the
original (above).

## Reverb

The game's only reverb is EAX 4, through the sound card: one reverb effect
in the first effect slot, every 3D voice sending to it. It reloads the slot
as the generic preset with full volume when the driver lets it, else sets
the sewer-pipe environment (**Open:** which of the two Creative's drivers
ended with). Each voice has a send, 0.15–1, set every frame by the race
camera (track.md, "Tunnels and reverb zones"): the followed car's voices
0.5 in a reverb zone, 0.75 with the camera in a tunnel, else the minimum;
the voice's room level is 2000 · log10 of half the send in millibels (a
per-voice value that steps 0.25 an update towards it).

It needs native EAX 4: the game probes the hardware and the EAX library,
and without it (no card offers it since Windows Vista; the game's own
setup turns EAX off then) it creates plain DirectSound and **plays no
reverb at all**; there is no software path. Engstrom therefore plays none.
An optional reverb in the EAX spirit is possible later from these rules.

