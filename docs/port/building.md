# Building

The port builds with CMake and Ninja, one CMake preset per target
(below). zlib, SDL3 and toml++ are downloaded and built by CMake when the
system does not have them; FFmpeg (the movies and music) is built once per
target by `tools/build_ffmpeg.sh`. Everything built or downloaded goes into
`build/`, which git ignores: it is made on each machine, and can be
deleted to start again.

## Requirements

| | Windows | Linux | macOS |
|---|---|---|---|
| Compiler | [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) (clang; x64 and ARM64 targets) | GCC 9+ or Clang 10+ | Xcode command-line tools |
| CMake, Ninja | 3.24+ (e.g. from the Visual Studio 2022 Build Tools) | 3.24+ | 3.24+ |
| FFmpeg's build | [MSYS2](https://www.msys2.org) with `make`, `nasm`, `diffutils` | `make`, `nasm` | `make`, `nasm` |

On Windows, llvm-mingw's `bin` folder goes on `PATH`, with CMake and Ninja
(a "Developer PowerShell for VS 2022" has them).

On Linux, SDL3 (built by CMake) also needs the system's window, sound and
input headers to have a window, sound and pads, and the movies' FFmpeg
needs `nasm`. On Ubuntu (tested on 26.04 under WSL2, GCC 15; the game
window runs there through WSLg on Vulkan):

```sh
sudo apt install build-essential cmake ninja-build pkg-config nasm python3 zlib1g-dev \
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxtst-dev libxkbcommon-dev \
  libwayland-dev wayland-protocols libegl-dev libdrm-dev libgbm-dev \
  libasound2-dev libpulse-dev libudev-dev libdbus-1-dev mesa-vulkan-drivers
```

Build in the Linux file system (a clone in your home folder), not on a
Windows drive under `/mnt`: it is many times faster. The game's own folder
can stay on the Windows drive (`--game /mnt/c/Games/Juiced`).

## From a fresh clone

In this order (`build/` does not exist yet):

1. Install the requirements above (on Linux the packages listed).
2. Build FFmpeg for your target, once: `tools/build_ffmpeg.sh` (on Windows
   in MSYS2, as in [Movies](#movies-ffmpeg)). It lands in
   `build/deps/ffmpeg-<target>`. Without it the port still builds and runs,
   only without movies; built later, it is picked up by configuring again.
3. Configure and build a preset, e.g. `cmake --preset linux-x64` and
   `cmake --build --preset linux-x64` (the first time downloads SDL3, zlib
   and toml++ into the preset's folder).
4. Run it, giving your Juiced folder once ([Run](#run)).

## Build

Each target has a CMake preset (`CMakePresets.json`), and each preset its
own folder, `build/<preset>`:

| Preset | What |
|---|---|
| `windows-x64` | Windows x64, developer build (tools, tests, testing options) |
| `windows-x64-release` | Windows x64, the game alone |
| `windows-arm64` | Windows on ARM64, developer build (cross-built with llvm-mingw; the tests run on an ARM64 machine) |
| `windows-arm64-release` | Windows on ARM64, the game alone (cross-built) |
| `linux-x64` | Linux x64, developer build |
| `linux-x64-release` | Linux x64, the game alone |
| `linux-arm64` | Linux ARM64, developer build (cross-built; the tests run under QEMU) |
| `linux-arm64-release` | Linux ARM64, the game alone (cross-built) |
| `macos-arm64` | macOS on Apple silicon, developer build |
| `macos-arm64-release` | macOS on Apple silicon, the game alone |
| `macos-x64` | macOS on Intel, developer build (builds on Apple silicon too; the tests need an Intel Mac or Rosetta) |
| `macos-x64-release` | macOS on Intel, the game alone |

```sh
cmake --preset linux-x64          # configure: build/linux-x64
cmake --build --preset linux-x64  # build
ctest --preset linux-x64          # the tests (developer presets)
```

The Windows presets use clang (llvm-mingw on `PATH`). `build/deps/` holds
what is built once per target and shared by its presets: FFmpeg
(`build/deps/ffmpeg-<target>`, the target being `windows-x64`,
`linux-arm64`...) and its source.

Options (see [architecture.md](architecture.md)):

| Option | Values | Default |
|---|---|---|
| `ENGSTROM_PLATFORM` | `sdl3` | `sdl3` |
| `ENGSTROM_GFX` | `sdl_gpu` | `sdl_gpu` |
| `ENGSTROM_FFMPEG_DIR` | an FFmpeg built by `tools/build_ffmpeg.sh` | `build/deps/ffmpeg-<target>` |

### Movies (FFmpeg)

The game's movies and music (Bink 1, WMA) and the formats mods may use
play through a small static FFmpeg 7.1.1 with only those decoders: video in
WebM, Matroska, MP4 or QuickTime (VP8, VP9, H.264, H.265, MPEG-4) or Ogg
(Theora); sound files in MP3, FLAC, WAV, Ogg (Vorbis, Opus), MP4 (AAC,
ALAC) or raw AAC. AV1 is not in (it would need the dav1d library). H.264,
H.265 and AAC are patent-encumbered in some countries; whoever distributes
builds should know that (the decoders themselves are LGPL). Build it once before configuring;
without it the port builds and runs with the movies left out (their screens
last as long as the movie would).

```sh
# Linux, macOS: needs make and nasm
tools/build_ffmpeg.sh                       # into build/deps/ffmpeg-<target>, by the compiler

# Windows: in an MSYS2 shell (pacman -S make nasm diffutils), with the
# compiler the port uses on PATH, cross-compiling for MinGW, e.g. llvm-mingw:
CC=x86_64-w64-mingw32-clang AR=llvm-ar NM=llvm-nm RANLIB=llvm-ranlib FFMPEG_CONFIGURE_EXTRA="--target-os=mingw32 --arch=x86_64 --enable-cross-compile"   sh tools/build_ffmpeg.sh
```

FFmpeg is LGPL 2.1 or later; this build enables none of its GPL parts.

### Developer tools and a release

`ENGSTROM_DEV_TOOLS` (on by default, off for `-DCMAKE_BUILD_TYPE=Release`)
builds the viewer, the check tools (`assetcheck`, `inputcheck`,
`racecheck`, `replaycheck`, `soundcheck`), the tests, and the game's testing
options. A release build is `engstrom` alone, and it takes only `--game`,
`--window` and `--no-exposure`:

(the `*-release` presets).

The game's testing options (developer builds only):

- `--first WINDOW`: start at that front-end window (e.g. `opts_bg`);
- `--shots DIR`: save the screen twice a second;
- `--autopilot`, `--no-intro`: the AI drives the player's car; races
  without their track intro;
- `--mute`: no sound out; everything still plays and keeps its timing,
  only silence reaches the speakers;
- `--ui-anchored`: the windows in the anchored 4:3 layout instead of the
  16:9 area (docs/port/frontend.md, "Wide screens");
- `--pad-prompts LAYOUT`: the prompts as with a pad of that face-button
  layout in use (`letters`, `letters-mirrored`, `shapes`), whatever is
  pressed (for screenshots without a pad);
- `--settings DIR` (any build, see "Where Engstrom keeps its files"):
  for tests, a scratch folder so a test never touches the real one;
- `--keys SCRIPT`: key presses fed through the game's own input, so only
  the game sees them and it needs no focus: comma-separated steps, a key
  name (`enter`, `esc`, `up`, `down`, `left`, `right`, `space`, `pgup`,
  `pgdn`, `ins`, `a`..`z`, ...) taps it, a number waits that many seconds,
  `shot` saves a screenshot, `quit` closes the game. A virtual pad (the
  letters layout, player 1 ahead of any real pad) is tapped with `pad_a`,
  `pad_b`, `pad_x`, `pad_y`, `pad_up`/`down`/`left`/`right` (the D-pad),
  `pad_start`, `pad_back`, `pad_lb`, `pad_rb`, `pad_lt`, `pad_rt`, and
  `pad_unplug` / `pad_plug` disconnect and connect it. `word:seconds`
  holds a key or pad button that long (`up:20` drives a race).
  `tap:<x>:<y>` taps there, `drag:<x>:<y>:<x2>:<y2>` moves a finger from
  one to the other, `hover:<x>:<y>` moves the mouse there (no
  button held) and `wheel:<notches>` turns its wheel (window fractions;
  docs/port/touch.md). On the
  arcade race list, `arcade:<n>` runs arcade race n (any series; the
  result is not judged, so the profile's progress stays); on a Challenge
  Series list, `challenge:<id>` runs that challenge (judged and saved:
  challenge-series.md). For example, untick
  the first soundtrack and audition the second:

  ```sh
  engstrom --first opts_bg --settings out/test-settings \
           --keys "6,enter,1.5,up,enter,2,shot,enter,0.6,down,0.3,pgdn,3,shot,esc,1.5,quit"
  ```
- `--diagnostics`: the log's diagnostics on (below).
- `--show-mirror`: a wet race draws the puddles' mirror (what the wet road
  reflects) in the screen's top right corner.
- `--lan-ports SEARCH,GAME,SEARCHTO`: the LAN game's ports, to run two or
  three copies on one machine, each with its own `--settings` folder: the
  host `18666,18667,28666`, a second copy `28666,28667,18666`, a third
  `38666,38667,18666` (each searches towards the host's search port).
- `--lan-fail-sends SECONDS`: from that many seconds after the LAN network
  starts, every send on the game port fails (the race's network-error box
  after 3 s).

On a console (no command line) the user folder's `dev.toml` sets these too:

```toml
[race]
exposure = false     # as --no-exposure
show-mirror = true   # as --show-mirror
passes-when-paused = true  # the car's reflection and shadows drawn on while paused
```

In a race, F9 or a pad's SELECT + L moves the graphics device to its next
render probe, where it has them (the vitaGL backend: `Probe` in
`device_vitagl.cpp`): no culling, no depth test, roads as Textured, the
ground magenta, no fog, no blending, then off again. The screen shows the
probe's number as white squares in its top left corner and the log names it
(`gfx: probe N, ...`). They tell which part of the drawing a fault seen on
one GPU only is in.

### The log

`engstrom.log` in the user's folder (the only log a console shows) has four
levels (`core/log.h`): errors, warnings, notes (what happened: the options
read, a race's result, a save) and diagnostics (frame and menu statistics,
timings, load summaries). `ENGSTROM_LOGS` (on with the developer tools)
builds all four; without it, as in a release, only errors are logged, and
the timing behind the statistics (`core::SectionTimer`, the devices' draw
times) is not done either.

Diagnostics are off until turned on: `--diagnostics`, or on a console (no
command line) a `dev.toml` in the user's folder:

```toml
[log]
diagnostics = true
```

With diagnostics a race logs its exposure every 120 measurements
(`exposure: bright end <0-255>, mean <0-255>, gain <0.8-2>`); a mean of 0
throughout means the measurement reads back black (Vita3K does that with
its `disable-surface-sync` on). The viewer and the check tools always log them. Errors and warnings reach
the file at once; other lines are written at most every 2 s (or once 16 KiB
wait), never once a frame.

What the graphics device holds is among them: each front-end screen's line
ends with `gpu N textures (X MiB), M meshes (Y MiB)`, and `gfx: holding`
lines come before a race, once it is loaded and after it. The counts before
one race and the next should match: anything more is something a race or a
screen made and kept (2026-12-05: arcade and career races give all back; the
menus keep 24 textures, 4 MiB, through a race).

### ARM64

Both are cross-built from x86-64 (the presets `windows-arm64-release`,
`linux-arm64`, `linux-arm64-release`, with the toolchain files in
`cmake/toolchains/`), FFmpeg built for the target first: `tools/build_ffmpeg.sh`
with the cross compiler puts it in `build/deps/ffmpeg-<target>`, where the
presets look.

- **Windows on ARM64**: llvm-mingw's `aarch64-w64-mingw32-*`
  (`windows-arm64-llvm-mingw.cmake`); FFmpeg with
  `CC=aarch64-w64-mingw32-clang` and `FFMPEG_CONFIGURE_EXTRA="--target-os=mingw32
  --arch=aarch64 --enable-cross-compile"`. Built and checked to be an ARM64
  executable; not yet run on an ARM64 machine.
- **Linux on ARM64**: Ubuntu's `crossbuild-essential-arm64` and the arm64
  versions of the Linux packages above (multiarch, from
  `ports.ubuntu.com`) (`linux-aarch64.cmake`); FFmpeg with
  `CC=aarch64-linux-gnu-gcc` (and its `ar`, `nm`, `ranlib`) and
  `--target-os=linux --arch=aarch64 --enable-cross-compile`. With
  `qemu-user` the tests run under QEMU through `ctest`, and the check tools
  with `qemu-aarch64 -L /usr/aarch64-linux-gnu`: all pass, and every car
  finishes all 75 races.

## Run

The tools take the folder of your Juiced installation (the one that
contains `Juiced.exe` and the `.dat` files). The game and the viewer take
it once with `--game DIR` and remember it (in the user's settings folder,
`game-folder.txt`); without it they use the first of these that holds the
game (`scripts.dat`): the remembered folder, the folder Engstrom itself is
in (so Engstrom can be put in the game's folder), then the original
game's install path from the Windows registry (`apppath`, then the
installer's uninstall entry). The check tools take the folder as their
first argument.

### Where Engstrom keeps its files

The user's folder holds `settings.toml`, `controls.toml`,
`game-folder.txt` (`picked-folder.txt` on macOS: below) and Engstrom's copies of the game's profiles
(`profiles\`; the game's own SAVE folder is only read). It is the first of:

1. the folder given with `--settings DIR` (made if missing);
2. a folder named `user` next to the executable, if there is one
   (portable: make it, and everything stays with Engstrom; on macOS in
   the app bundle's `Contents/Resources`);
3. the system's folder for Engstrom: `%APPDATA%\Engstrom\` on Windows,
   `~/.local/share/Engstrom/` on Linux (`$XDG_DATA_HOME`),
   `~/Library/Application Support/Engstrom/` on macOS, `/data/engstrom/`
   on the PS5, `ux0:data/Engstrom/` on the PS Vita. Builds before 2026-11-28 used an `Engstrom` folder inside
   it; its files are moved up once.

The game logs which one it uses ("user folder: ..."). Other platforms'
backends give their own system folder (`platform::defaultSettingsFolder`):
the console ports' save data areas, the phone apps' private storage
(architecture.md).

**Choosing the game's folder on macOS**: when Engstrom cannot find
Juiced, its error screen offers macOS's folder dialog (a click or a key;
Esc quits). The folder chosen is kept as its path in `picked-folder.txt`
in the user's folder and tried first from then on (before
`game-folder.txt`); a folder chosen that does not hold Juiced, or holds
it incompletely, is named on the error screen as "the folder you chose",
and it can be chosen again. Engstrom is not sandboxed, so the path alone
is enough; macOS may ask once whether Engstrom may read a folder in
Documents, Desktop, Downloads or on another drive
(`src/platform/sdl3/macos_picked_folder.cpp`, SDL's dialog). Checked
2026-12-16: the dialog opens as a sheet over the error screen, and a
folder kept is found at the next start; choosing in the dialog by hand is
still to be tried.

The original game's saves (to bring its profiles over) are read, never
written: on Windows from its own folder (`%APPDATA%\THQ\Juiced\SAVE`),
elsewhere from a copy of that folder put in the user's folder as
`game-saves/`.

**PS5** (homebrew): Engstrom itself (the program, `config/`, `data/`) is
the title's folder, `/data/homebrew/<title id>/`, replaced by an update.
The game's files go in `/data/engstrom/`, beside the settings and saves
(their names never clash), so reinstalling or updating Engstrom keeps
them; the search after the remembered folder and the title's own:
`/data/engstrom`, then `/mnt/usb0/engstrom`, `/mnt/usb1/engstrom`
(`platform::gameFolderHints`).

**PS Vita** (homebrew, in progress; [vita.md](vita.md)): the game's files
in `ux0:data/Engstrom/` beside Engstrom's own, else the same folder on
`uma0:` or `imc0:`.

**Switch 2** (homebrew; [switch2.md](switch2.md)): the game's files in
`sdmc:/switch/engstrom/` beside the NRO and Engstrom's own, else in
`sdmc:/engstrom/`.

**Android** (in progress; [android.md](android.md)): the game's files in
the app's external files folder, `Android/data/com.fthdgn.engstrom/files/`,
beside Engstrom's own.

**iOS / iPadOS** (started; [ios.md](ios.md)): the game's files in the
app's Documents folder (the Files app: On My iPhone / iPad > Engstrom), or a
`Juiced` folder in it, beside Engstrom's own.

The examples use `build/linux-x64`; on Windows the folder is
`build/windows-x64` (and the programs end in `.exe`).

The viewer has a mode for each job; `viewer help` lists them and
`viewer help <mode>` a mode's options, in groups (Game, Scene, Display,
Camera, Capture, Driving and races, Replay).

```sh
# Show a car. Left-drag orbits, right-drag pans, wheel zooms, Left/Right
# switches car, P cycles paints, R resets the camera, Esc quits.
build/linux-x64/src/apps/viewer/viewer car 350z --game <game-folder>

# Render one frame to a PNG and exit (for checking changes without a window).
build/linux-x64/src/apps/viewer/viewer car 350z --screenshot 350z.png --yaw 35 --pitch 15 --paint 5

# Debug views: normals, uv, colour, shadow (the shadow map as sampled), uv2 (its UVs)
build/linux-x64/src/apps/viewer/viewer car 350z --debug normals

# Show a track route (Left/Right switch routes); --zoom moves the camera closer.
build/linux-x64/src/apps/viewer/viewer track "Downtown Angel City" --route 0
build/linux-x64/src/apps/viewer/viewer track "Campbell Hills" --pitch 20 --zoom 0.25 --screenshot ch.png
# A car on the track's pole position, reflecting the track:
build/linux-x64/src/apps/viewer/viewer track "Downtown Angel City" --car 350z --time eve
# Time of day and weather: --time morn|noon|eve|night, --weather Clear|Wet (config/weather.toml)
build/linux-x64/src/apps/viewer/viewer track "Downtown Angel City" --time eve --weather Wet
# A UI window of ui.dat over a car, or over a track with --track:
build/linux-x64/src/apps/viewer/viewer ui hud_race --track "Campbell Hills"

# Races show the game's HUD (H hides it; --debug-hud the viewer's own).
# The camera is the game's chase camera (Insert: nearer / farther, Space: look back,
# Numpad 1 / 3: pan); C switches to an orbiting one (drag, wheel) and back.
# --steering-sensitivity 0..1: the options screen's stick sensitivity (default 0.5; lower = softer near centre).
# Drive a car with the game's controls (keyboard, gamepad, wheel); the game's handling on the track's collision.
build/linux-x64/src/apps/viewer/viewer drive 350z "Downtown Angel City"
# An arcade race from arcaderaces.txt (1-75): its track, conditions, your car and five opponents.
build/linux-x64/src/apps/viewer/viewer race 1
# Enter (or the camera button) skips the track intro; --skip-intro starts on the grid.
# Capture while running: F12 saves the frame on screen to out/captures/.
# --record saves frames as you play (default 2 a second; 30 for video, about
# 1.8 MB a frame at 720p), each listed in frames.csv with the time, the car's
# position and speed, and the camera. On exit it prints the ffmpeg command
# that turns the frames into a video.
build/linux-x64/src/apps/viewer/viewer race 75 --record out/race75
build/linux-x64/src/apps/viewer/viewer race 75 --record out/race75-video --record-fps 30
# Back to a captured spot: a frames.csv line's position and camera (yaw, pitch in degrees).
build/linux-x64/src/apps/viewer/viewer track "Downtown Angel City" --route 2 --time morn \
    --at -31289,-230,-53301 --yaw -6.5 --pitch 15 --distance 741 --screenshot spot.png
# Record a race and run it again (see tests/replays/README.md): --record-input saves your
# input, replay plays it back (and quits at its end), replaycheck compares with a baseline.
build/linux-x64/src/apps/viewer/viewer race 75 --record-input out/my75.jrp
build/linux-x64/src/apps/viewer/viewer replay out/my75.jrp
# Only part of it: --from simulates up to that time without drawing, --to (or
# --duration) quits there. Times count from the start of the replay, countdown
# included, as replaycheck's checkpoints and frames.csv's simulated_s do.
build/linux-x64/src/apps/viewer/viewer replay tests/replays/race45.jrp --from 115 --duration 8 --record out/race45-wall --record-fps 30
build/linux-x64/src/apps/replaycheck/replaycheck <game-folder> tests/replays [--update]
# Run every arcade race without graphics, all cars on the stand-in AI (a check that races finish).
# --trace <car> prints one car's state every half second.
build/linux-x64/src/apps/racecheck/racecheck <game-folder> [--trace <car>] [race numbers...]
# Compare the Challenge Series' targets with the AI's runs (without --check: write them;
# the committed ones are the Windows build's, a few differ here: docs/port/challenge-series.md).
python tools/challenge_targets.py build/linux-x64/src/apps/challengecheck/challengecheck <game-folder> --check

# See what the action layer reads from your keyboard, gamepads and wheels
# (--player 2: the second gamepad; --controls: your bindings; --rumble: test motors;
#  --ffb: force-feedback test pattern on a wheel).
build/linux-x64/src/apps/inputcheck/inputcheck <game-folder> DRIVER1
build/linux-x64/src/apps/inputcheck/inputcheck <game-folder> DRIVER1 --controls my-controls.toml --rumble

# Unit tests (no game files needed).
ctest --test-dir build

# Parse every texture, mesh, model, material and track file and report failures.
build/linux-x64/src/apps/assetcheck/assetcheck <game-folder> FileNames.list
```

`assetcheck` should report (with the community name list):

```
.boh                      428 ok     0 failed
.cld                      108 ok     0 failed
.d8g                      337 ok     0 failed
.d8m                     8157 ok     6 failed   (known: docs/formats/d8m-mesh.md)
.d8m (track materials)    108 ok     0 failed
.d8w                      108 ok     0 failed
.dds                       21 ok     0 failed
.ddt                     4120 ok     7 failed   (PS2 leftovers and a test file)
.dlh                      130 ok     0 failed
.dlh (undecoded blocks)      2 ok     0 failed   (docs/formats/track.md)
.pmd                    10034 ok     0 failed
.tdf                        9 ok     0 failed
dynamic_*.txt              73 ok     0 failed
```

## Shaders

The SDL GPU backend's shaders are written in HLSL
(`src/gfx/sdl_gpu/shaders/*.hlsl`) and committed in compiled form
(`compiled_shaders.inc`), so building needs no shader tools. After editing a
`.hlsl` file, regenerate it with `dxc` from the Vulkan SDK:

```sh
python -I tools/compile_shaders.py
```

It produces SPIR-V (Vulkan: Linux, Windows), DXIL (Direct3D 12: Windows)
and Metal source (MSL 2.1, macOS), the last made from the SPIR-V by
`spirv-cross` (also in the Vulkan SDK) with each texture, sampler and
constant buffer at its HLSL register number, the slots SDL's Metal backend
binds. On a Mac, `python3 -I tools/check_msl.py` compiles the embedded
Metal shaders with Apple's compiler (CI does).

The desktops' SDL is 3.4 (`cmake/Dependencies.cmake`), with our fixes in
`cmake/sdl3/*.patch`, applied when CMake fetches it:

- `d3d12-descriptor-overflow.patch`: SDL's Direct3D 12 backend checked
  only that its descriptor heap was not already full before writing a
  draw's descriptors, not that they all fit. A race draw binds 6 samplers;
  the sampler heap holds 2048, so the 342nd such draw in a command buffer
  wrote past the heap's end and crashed. The patch makes room for the
  whole draw first, moving to new heaps and binding every table again
  when it lacks it. Not in SDL's main branch (2026-12-04).
- `metal-ios-simulator.patch`: SDL_gpu's Metal backend wants a device of
  GPU family Apple3, which the iOS simulator's (the Mac's GPU) does not
  report, so not even the error screen got a window. The
  patch lets the simulator through (`TARGET_OS_SIMULATOR` only: a device
  is checked as before), to try the iOS port on a Mac (ios.md).
- `uikit-screen-keyboard-backspace.patch`: SDL's iOS text input sent the
  screen keyboard's backspace only while no hardware keyboard was
  connected (`SDL_HasKeyboard`), so with one connected (an iPad's, and the
  simulator always has the Mac's) a name could not be erased. The patch
  sends it unless a hardware key was just pressed (that key's own event
  is the backspace), as SDL already does for typed letters (2026-12-20).

On Windows Engstrom asks SDL for Vulkan, the backend the renderer is
checked on most (SDL 3.4 would take Direct3D 12 first). Direct3D 12, with
the patch, plays a race as Vulkan draws it (an arcade race at 1080p and
1440p, 2026-12-04). Without Vulkan SDL's own order applies;
`SDL_GPU_DRIVER=direct3d12` (or `vulkan`, `metal`) chooses one.

## Builds on GitHub

`.github/workflows/build.yml` builds every target on each push to `main`,
each pull request and on demand (Actions, "Build", "Run workflow"):
Windows x64 and ARM64 (llvm-mingw, FFmpeg in MSYS2), Linux x64 and ARM64
(native runners), macOS Apple silicon and Intel (one job on an Apple
silicon runner: the Intel build after the other, so a run waits for one
macOS runner, not two). Where the runner can run the tests (not Windows
ARM64 or macOS Intel), the developer build and its tests; the Metal
shaders checked on macOS; then the release build, uploaded as the
artifact `engstrom-<version>-<commit>-<target>` (the game, `config/`,
`data/`, the licence). Configures go through `tools/ci_configure.sh`:
ccache as the build's launcher, no precompiled headers (ccache cannot
cache their compiles), and the feature checks' results kept between runs
(`tools/ci_cmake_checks.sh`) while the runner image, the toolchain and the
CMake files stay the same.
The desktops are a job per operating system (`windows`, `linux`, `macos`),
each running its targets through `.github/workflows/desktop.yml`, so a
late or failing macOS runner holds up nothing else and is re-run on its
own (the run's page: that job, "Re-run").
The PS5 title, the Vita's VPK and the Switch 2's NRO are jobs of their
own, `-ps5`, `-vita` and `-switch2` ([ps5.md](ps5.md), [vita.md](vita.md),
[switch2.md](switch2.md)). Android's job, `-android`, builds the Gradle
project's release APK for both ABIs, signed with the release key from the
repository's secrets (`-android-debug`, the debug APK, without them, out of
releases; [android.md](android.md), "Signing"). The macOS job builds
`-ios` last, the app as an IPA signed ad hoc ([ios.md](ios.md)), allowed to
fail without failing macOS (a release waits for it: re-run that job). `<version>-<commit>` is the project's
version and the commit (`0.0.2-1a2b3c4`; `tools/ci_version.sh`); a
release renames them without the commit. A newer push to the same branch
cancels the run before it.

Each artifact carries a build provenance attestation (pushes and manual
runs; not pull requests; only while the repository is public, as GitHub
keeps none for a personal account's private one): a signed record of the
workflow, commit and runner that made its zip. To check a download:

```sh
gh attestation verify engstrom-<version>-<target>.zip -R fthdgn-gh/Engstrom
```

Kept between runs, so a run rebuilds only what changed:

- FFmpeg, per target, until `tools/build_ffmpeg.sh` changes;
- the compiled objects, per target, through ccache (CMake's
  `CMAKE_C/CXX_COMPILER_LAUNCHER`): ours and SDL3's, zlib's and toml++'s,
  for both builds;
- llvm-mingw, by version, and MSYS2's packages (Windows).

On macOS the game is an app bundle, `Engstrom.app` (its icon, `config/`
and `data/` in `Contents/Resources`, the folder SDL gives as the program's;
the program alone in `Contents/MacOS`). It is not
signed with a developer identity, so a downloaded one needs its quarantine
flag removed (`xattr -dr com.apple.quarantine Engstrom.app`) before it
runs. On Windows the icon is a resource in `engstrom.exe`; everywhere the
window takes it from `data/icon.png` (docs/branding/, made by
`tools/make_branding.py`).

## Releases

The version is written once, in `project(Engstrom VERSION x.y.z)` at the top
of `CMakeLists.txt`. From it come the macOS bundle's version, the Windows
executable's, the first line of the log, the Vita's `APP_VER` (`00.01` for
0.0.1: the minor and patch a digit each) and the PS5's `contentVersion`
(`00.000.001`). The PS5's `cmake/ps5/sce_sys/param.json` is committed, as
ProsperoStore's catalog reads it at the release tag, so it is written there
too; every build checks the two agree.

To release:

1. Raise the version in `CMakeLists.txt` and `contentVersion` in
   `cmake/ps5/sce_sys/param.json` (the PS5 and the store find updates by it,
   so it only ever rises), commit and push to main. Its Build run must pass
   (re-run a job that failed for the runner's sake); push nothing more to
   main until it has, as a newer push cancels it.
2. Tag that commit `v<version>` and push the tag. The Release workflow
   (`.github/workflows/release.yml`) builds nothing: it checks the tag
   against the version, waits for the commit's Build run on main if it is
   still going, and makes a draft release of that run's artifacts, renamed
   from `engstrom-<version>-<commit>-<target>` (the same files: only the
   version is compiled in): each byte for byte as uploaded and attested,
   the PS5's named after its title ID (`PPSA98371.zip`, as the catalog takes it), its
   package on its own (`engstrom-<version>-ps5.pkg`: [ps5.md](ps5.md), "The package"), the Vita's VPK on its own as well (`engstrom-<version>-vita.vpk`, for
   VitaDB), Android's APK and iOS's IPA on their own too
   (`engstrom-<version>-android.apk`, `-ios.ipa`; since 0.2.3), and
   `SHA256SUMS`. With no signed APK or no IPA (the iOS step may fail
   without failing the run) no draft is made.
3. Write the notes on the draft (they are the store's release notes too) and
   publish it.
4. The stores ([stores.md](stores.md)): ProsperoStore's daily job proposes
   the new release for the listing (`apps/PPSA98371.json` in
   darkxex/ps5-homebrew-catalog) and Brewstore's catalog follows it by
   itself; VitaDB gets a `[NEW/UPDATE]` issue.
