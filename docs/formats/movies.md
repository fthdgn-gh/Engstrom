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
`.webm`, `.ogv`, `.mkv`, `.mp4`, `.m4v` and `.mov` are tried, in that
order, before `.bik` (video VP8, VP9, Theora, H.264, H.265, MPEG-4; sound
Vorbis, Opus, AAC, MP3, FLAC, ALAC, PCM;
[../port/building.md](../port/building.md#movies-ffmpeg)).
**Sound**: the boot movies carry a stereo Bink audio track (`THQ` and
`juicegames` 48 kHz, `JuicedCGI_PC` 44.1 kHz, the intro's music); the
menus' backgrounds (`hub_01` and the other `*_01`) have none; the Show Off
tutorials (`whatis`, `180`, `bootleg`...) five mono tracks, one per
language: Bink picks the track whose **id** is the language's number (0
English, 1 French, 2 German, 3 Italian, 4 Spanish; the files store them in
the order 0 1 3 4 2); a file with a single track plays it in every
language; a language without a track (Czech, Polish, Russian) plays none.
The port decodes the language's track whole as a movie starts and plays it
from the movie's start through the front end's sound
(`video::Decoder::audio`, `assets::Language::movieTrack`,
`play::FrontEndAudio::playMovieSound`); a movie that stops or gives way to
another stops its sound. The window's code sets its movie's volume (the
Bink volume, trunc(v × 32768) each frame): THQ 0.3, Juice Games 0.7, the
intro 1.0, with no volume option in it (`movie_volume` in
config/frontend.toml); the tutorials play at the SFX option.

### The Show Off tutorials

`vid_tutorial` (SHOWOFF TUTORIAL VIDEOS): a bottom menu of WHAT IS
SHOWOFF?, 180 SPIN, BOOTLEG TURN, 360 SPIN, DONUT, J TURN, DRIFTING,
BOOMERANG, MOVE COMBINATIONS and DONE over its movie. It opens on the
first, playing `whatis` (`whatis_spanish` in Spanish; this install has no
such file, so the port falls back on `whatis`). SELECT plays the item's
movie (`whatis`, `180`, `bootleg`, `360`, `donut`, `jturn`, `drift`,
`boomerang`, `combo`), looped, from its start (the same one again too);
moving along the menu changes nothing. DONE or BACK goes back to the
window that asked. Its COVER box is never seen (shown and hidden at once).

It is reached by "VIEW SHOWOFF TUTORIAL?" (yes / no):

- **Arcade**: choosing a Show Off race asks it once per visit of the
  series list; either way the race then loads (after the videos too).
- **Custom race**: the setup asks it as it opens, once each time SHOWOFF
  is chosen; after the videos the setup opens again from its first page.
- **Extras**: VIDEOS opens it directly.
- **Career**: a Show Off event's car choice asks it as it opens, once per
  meeting (the meeting's screen resets it); after the videos the car choice
  opens again.
