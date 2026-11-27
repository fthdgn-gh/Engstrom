# Building

The port builds with CMake and Ninja. zlib, SDL3 and toml++ are downloaded and built
by CMake when they are not installed, so a compiler, CMake and Ninja are all
you need.

## Requirements

| | Windows | Linux | macOS |
|---|---|---|---|
| Compiler | Visual Studio 2022 Build Tools (Desktop C++) | GCC 9+ or Clang 10+ | Xcode command-line tools |
| CMake | 3.24+ | 3.24+ | 3.24+ |
| Ninja | yes | yes | yes |

On Windows, run the commands from a "Developer PowerShell for VS 2022" (or
after `Launch-VsDevShell.ps1`), so the compiler is on `PATH`.

On Linux, SDL3 (built by CMake) also needs the system's window, sound and
input headers to have a window, sound and pads, and the movies' FFmpeg
needs `nasm`. On Ubuntu (tested on 26.04 under WSL2, GCC 15; the game
window runs there through WSLg on Vulkan):

```sh
sudo apt install build-essential cmake ninja-build pkg-config nasm python3 zlib1g-dev \
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxkbcommon-dev \
  libwayland-dev wayland-protocols libegl-dev libdrm-dev libgbm-dev \
  libasound2-dev libpulse-dev libudev-dev libdbus-1-dev mesa-vulkan-drivers
```

Build in the Linux file system (a clone in your home folder), not on a
Windows drive under `/mnt`: it is many times faster. The game's own folder
can stay on the Windows drive (`--game /mnt/c/Games/Juiced`).

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
```

Options (see [architecture.md](architecture.md)):

| Option | Values | Default |
|---|---|---|
| `ENGSTROM_PLATFORM` | `sdl3` | `sdl3` |
| `ENGSTROM_GFX` | `sdl_gpu` | `sdl_gpu` |
| `ENGSTROM_FFMPEG_DIR` | an FFmpeg built by `tools/build_ffmpeg.sh` | `build/ffmpeg` |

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
tools/build_ffmpeg.sh                       # into build/ffmpeg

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

```sh
cmake -S . -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release
```

The game's testing options (developer builds only):

- `--first WINDOW`: start at that front-end window (e.g. `opts_bg`);
- `--shots DIR`: save the screen twice a second;
- `--autopilot`, `--no-intro`: the AI drives the player's car; races
  without their track intro;
- `--mute`: no sound out; everything still plays and keeps its timing,
  only silence reaches the speakers;
- `--settings DIR`: a settings folder in place of the user's (options,
  controls), so a test never touches the real one;
- `--keys SCRIPT`: key presses fed through the game's own input, so only
  the game sees them and it needs no focus: comma-separated steps, a key
  name (`enter`, `esc`, `up`, `down`, `left`, `right`, `space`, `pgup`,
  `pgdn`, `ins`, `a`..`z`, ...) taps it, a number waits that many seconds,
  `shot` saves a screenshot, `quit` closes the game. For example, untick
  the first soundtrack and audition the second:

  ```sh
  engstrom --first opts_bg --settings out/test-settings \
           --keys "6,enter,1.5,up,enter,2,shot,enter,0.6,down,0.3,pgdn,3,shot,esc,1.5,quit"
  ```

### ARM64

Both are cross-built from x86-64, with a toolchain file in
`cmake/toolchains/` and FFmpeg built for the target first
(`tools/build_ffmpeg.sh <dir>` with the cross compiler, then
`-DENGSTROM_FFMPEG_DIR=<dir>`).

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

The viewer has a mode for each job; `viewer help` lists them and
`viewer help <mode>` a mode's options, in groups (Game, Scene, Display,
Camera, Capture, Driving and races, Replay).

```sh
# Show a car. Left-drag orbits, right-drag pans, wheel zooms, Left/Right
# switches car, P cycles paints, R resets the camera, Esc quits.
build/src/apps/viewer/viewer car 350z --game <game-folder>

# Render one frame to a PNG and exit (for checking changes without a window).
build/src/apps/viewer/viewer car 350z --screenshot 350z.png --yaw 35 --pitch 15 --paint 5

# Debug views: normals, uv, colour, shadow (the shadow map as sampled), uv2 (its UVs)
build/src/apps/viewer/viewer car 350z --debug normals

# Show a track route (Left/Right switch routes); --zoom moves the camera closer.
build/src/apps/viewer/viewer track "Downtown Angel City" --route 0
build/src/apps/viewer/viewer track "Campbell Hills" --pitch 20 --zoom 0.25 --screenshot ch.png
# A car on the track's pole position, reflecting the track:
build/src/apps/viewer/viewer track "Downtown Angel City" --car 350z --time eve
# Time of day and weather: --time morn|noon|eve|night, --weather Clear|Wet (config/weather.toml)
build/src/apps/viewer/viewer track "Downtown Angel City" --time eve --weather Wet
# A UI window of ui.dat over a car, or over a track with --track:
build/src/apps/viewer/viewer ui hud_race --track "Campbell Hills"

# Races show the game's HUD (H hides it; --debug-hud the viewer's own).
# The camera is the game's chase camera (Insert: nearer / farther, Space: look back,
# Numpad 1 / 3: pan); C switches to an orbiting one (drag, wheel) and back.
# --steering-sensitivity 0..1: the options screen's stick sensitivity (default 0.5; lower = softer near centre).
# Drive a car with the game's controls (keyboard, gamepad, wheel); the game's handling on the track's collision.
build/src/apps/viewer/viewer drive 350z "Downtown Angel City"
# An arcade race from arcaderaces.txt (1-75): its track, conditions, your car and five opponents.
build/src/apps/viewer/viewer race 1
# Enter (or the camera button) skips the track intro; --skip-intro starts on the grid.
# Capture while running: F12 saves the frame on screen to out/captures/.
# --record saves frames as you play (default 2 a second; 30 for video, about
# 1.8 MB a frame at 720p), each listed in frames.csv with the time, the car's
# position and speed, and the camera. On exit it prints the ffmpeg command
# that turns the frames into a video.
build/src/apps/viewer/viewer race 75 --record out/race75
build/src/apps/viewer/viewer race 75 --record out/race75-video --record-fps 30
# Back to a captured spot: a frames.csv line's position and camera (yaw, pitch in degrees).
build/src/apps/viewer/viewer track "Downtown Angel City" --route 2 --time morn \
    --at -31289,-230,-53301 --yaw -6.5 --pitch 15 --distance 741 --screenshot spot.png
# Record a race and run it again (see tests/replays/README.md): --record-input saves your
# input, replay plays it back (and quits at its end), replaycheck compares with a baseline.
build/src/apps/viewer/viewer race 75 --record-input out/my75.jrp
build/src/apps/viewer/viewer replay out/my75.jrp
# Only part of it: --from simulates up to that time without drawing, --to (or
# --duration) quits there. Times count from the start of the replay, countdown
# included, as replaycheck's checkpoints and frames.csv's simulated_s do.
build/src/apps/viewer/viewer replay tests/replays/race45.jrp --from 115 --duration 8 --record out/race45-wall --record-fps 30
build/src/apps/replaycheck/replaycheck <game-folder> tests/replays [--update]
# Run every arcade race without graphics, all cars on the stand-in AI (a check that races finish).
# --trace <car> prints one car's state every half second.
build/src/apps/racecheck/racecheck <game-folder> [--trace <car>] [race numbers...]

# See what the action layer reads from your keyboard, gamepads and wheels
# (--player 2: the second gamepad; --controls: your bindings; --rumble: test motors;
#  --ffb: force-feedback test pattern on a wheel).
build/src/apps/inputcheck/inputcheck <game-folder> DRIVER1
build/src/apps/inputcheck/inputcheck <game-folder> DRIVER1 --controls my-controls.toml --rumble

# Unit tests (no game files needed).
ctest --test-dir build

# Parse every texture, mesh, model, material and track file and report failures.
build/src/apps/assetcheck/assetcheck <game-folder> FileNames.list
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

It produces SPIR-V (Vulkan: Linux, Windows) and DXIL (Direct3D 12: Windows).
**Open:** Metal shaders for macOS, which need SDL_shadercross.
