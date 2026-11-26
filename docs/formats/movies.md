# Movies (`movies\*.bik`)

The game's movies are Bink 1 files (RAD Game Tools), revision `i`
(`BIKi`), in the install's `movies` folder: the logos and the intro at boot,
the menus' looping backgrounds, the Show Off tutorials, the career's
characters (one folder each: `Biggi`, `Carlos`, ...). The front end names
them without the extension (`Movie THQ` in `splash.ui`,
[ui-windows.md](ui-windows.md)).

## Header

The first 36 bytes, little-endian 32-bit fields:

| Offset | Field |
|---|---|
| 0x00 | `BIKi` |
| 0x04 | file size minus 8 |
| 0x08 | frame count |
| 0x0C | the largest frame's size in bytes |
| 0x10 | frame count (again) |
| 0x14 | width |
| 0x18 | height |
| 0x1C | frame rate numerator |
| 0x20 | frame rate denominator |

The length is frames x denominator / numerator: `THQ` 181 frames at 25 a
second (7.24 s), `juicegames` 365 at 30 (12.17 s; its last part is Intel's
"Runs great on Pentium 4"), `JuicedCGI_PC` 2492 at 25 (99.68 s, the intro,
800 x 450), `hub_01` 1765 at 25 (70.6 s, 640 x 480, the menus' background).
Reader: `assets::readMovieInfo`. The frames are decoded by `video::Decoder`
(FFmpeg's Bink decoders, [../port/building.md](../port/building.md#movies-ffmpeg))
and shown by `play::MoviePlayer`, one movie at a time as in the game. A mod
can put a movie of the same name in another format in its `movies` folder:
`.webm` (VP8, VP9), `.ogv` (Theora) and `.mkv` are tried before `.bik`.
**Sound**: the boot movies carry a stereo Bink audio track (`THQ` and
`juicegames` 48 kHz, `JuicedCGI_PC` 44.1 kHz, the intro's music); the
menus' backgrounds (`hub_01` and the other `*_01`) have none; the tutorial
movies (`180`, `donut`, `whatis`...) five mono tracks (what each is for:
open). The port decodes a movie's first track whole as it starts and plays
it from the movie's start through the front end's sound
(`video::Decoder::audio`, `play::FrontEndAudio::playMovieSound`); a movie
that stops or gives way to another stops its sound. Open: the boot sets a
value of 0.3 / 0.7 / 1.0 on the THQ, Juice Games and intro movies, not
traced; if it is their volume, the port plays them too loud (it plays them
as recorded), and which volume setting (MUSIC or SFX) applies.
