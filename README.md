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
- [ ] Career: playable from a new career's intro through events, the grid walk, bets, pink slips, results, respect, the dealership, the workshop, the phone, hosting, advice and the crew, saved in the game's format; still being checked against the original ([docs/formats/career.md](docs/formats/career.md))
- [ ] Garage: tuning, upgrades and customisation
- [ ] The other material programs; track dynamic objects
- [x] Windows, Linux and macOS on x64 and ARM64, built by CI
- [ ] Switch 2 (homebrew NRO): runs on the console, built by CI; the CI build still to be tried on the console ([docs/port/switch2.md](docs/port/switch2.md))
- [ ] PS Vita: races run on the console, career races too, still being made faster ([docs/port/vita.md](docs/port/vita.md))

## Playing

Download the game for your platform from the
[latest release](https://github.com/fthdgn-gh/Engstrom/releases/latest):
`engstrom-<version>-<target>`, for example `engstrom-0.0.1-macos-arm64`,
`PPSA98371.zip` for the PS5, the `.apk` for Android and the `.ipa` for
iPhone and iPad. For the newest build, each CI run (the repository's Actions
tab, workflow "Build") uploads the same packages. You also need your own
Juiced folder: the one with `Juiced.exe` and `scripts.dat`, copied from a
Windows install if need be.

Start the game once with `--game` and the path to that folder. Engstrom
remembers it, so later starts need nothing. If it cannot find the game, its
log (`engstrom.log` in the user folder below) lists every folder it tried.

**macOS** (`macos-arm64` for Apple silicon, `macos-x64` for Intel)

1. Put `Engstrom.app` in Applications.
2. It is not signed with a developer identity, so clear the download's
   quarantine flag once (again after each update):
   `xattr -dr com.apple.quarantine /Applications/Engstrom.app`
3. Put the game anywhere you like, for example `~/Games/Juiced` (not in
   `/Library`, which needs an administrator to change), and start it once:
   `/Applications/Engstrom.app/Contents/MacOS/Engstrom --game ~/Games/Juiced`
4. From then on, open it like any other app.

Settings, saves and the log: `~/Library/Application Support/Engstrom/`
(Finder hides `~/Library`: Go > Go to Folder, ⇧⌘G).

**Linux** (`linux-x64` or `linux-arm64`)

1. Unpack the download anywhere, for example `~/Games/Engstrom`, keeping
   `config/` and `data/` next to `engstrom`. If it will not start
   ("Permission denied"), run `chmod +x engstrom`.
2. It draws with Vulkan, so the system needs a Vulkan driver (on Ubuntu,
   `mesa-vulkan-drivers` or your GPU vendor's driver).
3. Start it once: `./engstrom --game ~/Games/Juiced`.

Settings, saves and the log: `~/.local/share/Engstrom/` (or
`$XDG_DATA_HOME/Engstrom/`).

**Windows:** with Juiced installed, Engstrom finds it through the registry.
Otherwise put Engstrom (with its `config/` and `data/`) in the Juiced
folder, or use `--game` as above.

**PS5** (homebrew: a jailbroken console with etaHEN and ShadowMountPlus;
[docs/port/ps5.md](docs/port/ps5.md))

1. Unpack `PPSA98371.zip`: it holds the title's folder, `PPSA98371/`.
2. Copy that folder over FTP (etaHEN's FTP server) to
   `/data/homebrew/PPSA98371/`. An update replaces the whole folder.
3. Copy the contents of your Juiced folder (`scripts.dat` and the rest)
   into `/data/engstrom/`. Engstrom also looks in `engstrom/` on a USB
   drive (`/mnt/usb0/engstrom`, `/mnt/usb1/engstrom`).
4. Start Engstrom from the home screen, where ShadowMountPlus lists the
   titles in `/data/homebrew/`.

Settings, saves and the log: `/data/engstrom/` too (an update leaves it
alone). To bring your PC profiles over, copy the PC game's `SAVE` folder
there as `/data/engstrom/game-saves/`.

**PS Vita** (homebrew: a Vita with HENkaku or Ensō;
[docs/port/vita.md](docs/port/vita.md)). Still in progress: races run at
20-23 fps. Download
`engstrom-<version>-vita` like the others; to build it yourself, see vita.md, "How
it is built".

1. Install `engstrom-vita.vpk` with VitaShell.
2. The Vita compiles the game's shaders itself, with Sony's shader
   compiler: `libshacccg.suprx` in `ur0:data/`, extracted on your own
   console (most vitaGL ports need it, and their guides show how).
3. Copy the contents of your Juiced folder into `ux0:data/Engstrom/`
   (or `uma0:data/Engstrom/`, `imc0:data/Engstrom/`), with VitaShell over
   USB or FTP.
4. Start Engstrom from the LiveArea. A screen can pause the first time it
   shows while its shaders compile.

Settings, saves and the log: `ux0:data/Engstrom/`.

**Switch 2** (homebrew: a console running kaiHEN, programs started from
hbmenu; [docs/port/switch2.md](docs/port/switch2.md))

1. Unpack `engstrom-<version>-switch2` at the root of the SD card: it
   holds `switch/engstrom/engstrom.nro`. An update replaces the NRO.
2. Copy the contents of your Juiced folder (`scripts.dat` and the rest)
   into the same folder, `sdmc:/switch/engstrom/` (or `sdmc:/engstrom/`).
3. Start Engstrom from hbmenu.

Settings, saves and the log: `sdmc:/switch/engstrom/` too. To bring your
PC profiles over, copy the PC game's `SAVE` folder there as `game-saves/`.

**Android** (Android 8 or later, an ARM64 phone or tablet;
[docs/port/android.md](docs/port/android.md))

1. Install `engstrom-<version>-android.apk` (allow your browser or file
   manager to install apps when Android asks). An update installs over it.
2. Start Engstrom. When it cannot find the game, tap the screen and choose
   your Juiced folder (copied anywhere on the device, Download say, or a
   memory card). Engstrom remembers it.
3. Or copy the contents of your Juiced folder into
   `Android/data/com.fthdgn.engstrom/files/` (over USB from a PC).

Settings, saves and the log: `Android/data/com.fthdgn.engstrom/files/`.

**iPhone and iPad** (iOS / iPadOS 15 or later; [docs/port/ios.md](docs/port/ios.md))

1. Install `engstrom-<version>-ios.ipa` with a sideloading installer
   (AltStore, SideStore, Sideloadly), which signs it with your Apple ID.
   With a free Apple ID it has to be signed again every 7 days.
2. Copy your Juiced folder to the device (the Files app: On My iPhone,
   iCloud Drive, a USB drive), start Engstrom, tap the screen and choose
   it. Or copy its contents into On My iPhone (iPad) > Engstrom.

Settings, saves and the log: On My iPhone (iPad) > Engstrom.

To keep everything in one place (a USB stick, say), make a folder named
`user` next to the program (on macOS in `Engstrom.app/Contents/Resources`),
or pass `--settings DIR`. More in
[docs/port/building.md](docs/port/building.md), "Run".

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
toml++ (MIT), zstd's decoder (BSD; J1CustomCars car packages) and, for
movies, FFmpeg (LGPL 2.1 or later; built from its sources by
`tools/build_ffmpeg.sh` with none of its GPL parts, and linked statically:
its source is at https://ffmpeg.org, version and download pinned in that
script).
On the Switch 2 also libounce (ISC and MIT), OunceVK (Mesa's NVK: MIT) and
sdl3-nx (zlib licence), linked statically (docs/port/switch2.md).

Its own font is Noto Sans (SIL Open Font License 1.1: `data/fonts/NotoSans-OFL.txt`,
shipped beside it in `data/fonts/` and compiled in), drawn with stb_truetype
(public domain / MIT).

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
