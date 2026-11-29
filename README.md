<p align="center"><img src="docs/branding/banner.svg" alt="Engstrom" width="100%"></p>

# Engstrom

An open, readable reimplementation of a 2005 street-racing game engine,
compatible with the PC release of **Juiced** (Juice Games / THQ). It aims at
a native port for Windows, Linux and macOS on x86-64 and ARM, and later
handhelds, phones and consoles (see the [roadmap](docs/ROADMAP.md)).

Engstrom does not contain or distribute any part of the game. You need your
own copy; the port reads its data files from your installation.

**About the name.** In the game's files, the district players know as San
Ricardo goes by another name: its tracks, routes and intro cameras are all
filed under `Engstrom`. A corner of the city that lives on mostly in the
data seemed a fitting name for a project built on reading that data.

## Status

Early development. The plan, and how far each part of the game is
understood and ported, is in [docs/ROADMAP.md](docs/ROADMAP.md).

- [x] `.dat` archives understood ([docs/formats/dat-archive.md](docs/formats/dat-archive.md))
- [x] Audio banks understood ([docs/formats/audio-banks.md](docs/formats/audio-banks.md))
- [x] Start-up and settings documented ([docs/formats/startup.md](docs/formats/startup.md))
- [x] File types surveyed ([docs/formats/README.md](docs/formats/README.md))
- [x] Materials, textures, meshes, model hierarchies and UI windows documented, with readers in `tools/`
- [x] Input layer: keyboard, gamepads (XInput, DirectInput, PlayStation, ...) and wheels via SDL3, with the game's own actions and bindings
- [x] Port architecture and first build: a car viewer ([docs/port/](docs/port/))
- [x] Cars: stock parts, wheels, paint, glass, metallic/pearlescent paint, reflections, lights, damage
- [x] Tracks: geometry, baked shadow maps, sky, atmosphere, weather and time of day, wet roads
- [x] Car physics: the game's vehicle model on the track's collision, with walls and car-to-car contact ([docs/formats/car-dynamics.md](docs/formats/car-dynamics.md))
- [x] Races: the game's AI opponents, every race type, the HUD, pause, results and replays
- [x] Sound and video: engines, car and world sounds, the soundtrack, the movies
- [x] Front end: boot, profiles, main menu, options, 8 languages
- [x] Arcade mode: the series and 75 races, unlocks and progress saved to the player's profile; custom race
- [ ] Career: playable from a new career's intro through events, the grid walk, bets, pink slips, results, respect and the dealership, saved in the game's format; the workshop, phone, hosting and crew to come ([docs/formats/career.md](docs/formats/career.md))
- [ ] Garage: tuning, upgrades and customisation
- [ ] The other material programs; track dynamic objects
- [x] Windows, Linux and macOS on x64 and ARM64, built by CI
- [ ] PS Vita: races run on the console, still being made faster ([docs/port/vita.md](docs/port/vita.md))

## Layout

| Path | What |
|---|---|
| [`docs/`](docs/) | How we work, the roadmap, file formats, the port's design |
| [`src/`](src/) | The port: core, asset readers, scene, game, gfx and platform backends, apps |
| [`tools/`](tools/) | Format readers |
| [`config/`](config/) | Game tables the port needs, as plain text |
| [`tests/`](tests/) | Unit tests and recorded races |

Start with [docs/CONVENTIONS.md](docs/CONVENTIONS.md). To build and run the
game (Windows, Linux and macOS, x64 and ARM64), see
[docs/port/building.md](docs/port/building.md), "From a fresh clone".

## Tools

All tools are Python 3 with no dependencies. `GAME` below is your game
folder.

```sh
python -I tools/dat.py GAME/scripts.dat --list --names FileNames.list
python -I tools/audiobank.py GAME/audio/cars/350z/350z.dat --extract out/350z
python -I tools/ddt.py dump GAME/textures.dat out/textures --names FileNames.list --limit 20
python -I tools/track.py --install GAME routes "Campbell Hills"
python -I tools/track.py --install GAME check
```

`tools/track.py` also reads the folder from `ENGSTROM_GAME_DIR`.

`FileNames.list` names the archives' entries and is not part of this
repository; download it from
[Ekey/JCED.DAT.Tool](https://github.com/Ekey/JCED.DAT.Tool)
(`JCED.Unpacker/JCED.Unpacker/Projects/FileNames.list`).

## Licence

Engstrom is free software: you can redistribute it and/or modify it under
the terms of the GNU General Public License, version 3 or (at your option)
any later version. See [LICENSE](LICENSE).

Third-party code it builds with: SDL3 (zlib licence), zlib (zlib licence),
toml++ (MIT) and, for movies, FFmpeg (LGPL 2.1 or later; built from its sources by
`tools/build_ffmpeg.sh` with none of its GPL parts, and linked statically:
its source is at https://ffmpeg.org, version and download pinned in that
script).

## Legal

Engstrom is an unofficial, non-commercial fan project. It is not affiliated
with, endorsed by, or connected to THQ, Juice Games, or the current owners of
Juiced.

- **Bring your own copy.** The repository contains no game data, no
  executables and no code from the original game. The port reads files from
  an installation you own.
- **Rewritten code.** The code is written from our understanding of the
  game's behaviour and file formats, not copied from the original, for
  interoperability with the data files you own.
- **Nothing to circumvent.** Engstrom does not ship, patch or modify the
  game's executable, does not deal with copy protection, and is not a way
  around buying the game.
- **Trademarks.** Juiced and all car, manufacturer, and part names are
  trademarks of their respective owners and are used only to describe
  compatibility.

If you hold rights to Juiced and have a concern, please open an issue or
contact the maintainer; we will respond promptly.

## Acknowledgements

- Ekey: JCED.DAT.Tool, the archive format and path list
- jTommy: JuicedUnDAT / JuicedUnAudioDAT, used as reference output
- GrimMaple and contributors: JuicedFixes
