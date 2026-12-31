# Port architecture

How the Engstrom port is organised: the layers, the interfaces between the
game and a platform, and the rules that keep them apart. What works on which
target is in the [roadmap](../ROADMAP.md), how to build it in
[building.md](building.md).

## Targets

| Target | CPU, memory | Graphics | Notes |
|---|---|---|---|
| Windows, Linux, macOS | x86-64, ARM64 | Vulkan, Metal, D3D12 (SDL GPU) | The development targets |
| iOS, Android | ARM64 (Android's emulator: x86-64) | Metal, Vulkan (SDL GPU) | Touch keys feed the action layer ([touch.md](touch.md)); the player picks the game's folder ([ios.md](ios.md), [android.md](android.md)) |
| PlayStation Vita | 32-bit ARM, 512 MB | vitaGL | The design floor for the full game ([vita.md](vita.md)) |
| PS5 | x86-64 | Vulkan (SDL GPU on RADV) | Homebrew ([ps5.md](ps5.md)) |
| Switch 2 | ARM64 | Vulkan (SDL GPU on NVK) | Homebrew ([switch2.md](switch2.md)) |
| PS4 | x86-64 | Not started | |
| PSP (stretch) | MIPS 333 MHz, 32–64 MB | Fixed-function (GU) | Needs converted, reduced assets; only if the Vita runs at a good frame rate |

## Principles

1. **Game code never sees a platform.** Game logic, formats and scene code
   use only standard C++ and our own interfaces. Platform, GPU and sound
   code lives behind three small ones: `platform::`, `gfx::Device` and
   `audio::Output`.
2. **Backends are swappable.** Each interface's backend is selected at build
   time with a CMake option ([Build](#build)). Adding a target means a
   toolchain, and a backend where the ones we have do not fit, not touching
   game code.
3. **Plan for the smallest target.** The Vita is 32-bit ARM with 512 MB of
   RAM and an OpenGL ES 2-class GPU (through vitaGL). So:
   - parse files field by field with explicit little-endian reads; never cast
     file bytes to structs (pointer size and padding differ between targets);
   - keep the GPU interface to what OpenGL ES 2 can do: textures, vertex and
     index buffers, a fixed set of shader programs, blend/depth/cull state;
   - keep 16-bit indices and the game's own vertex layouts;
   - decode on the CPU any texture format a backend cannot sample (DXT is
     supported by Vulkan, Metal and the Vita's GXM, so this is a fallback).

   The PSP is below this floor (a few tens of MB, a fixed-function GPU): it
   would run converted assets (smaller textures, merged draw calls) made by
   an offline tool, so its limits do not shape the game code.
4. **Results do not depend on the CPU.** The physics runs on floats; other
   compilers and CPUs (ARM, consoles) round differently, so replays compare
   finish times and order across machines, and nothing in the game may
   depend on bit-exact floats.
5. **The original game is the reference, for behaviour only.** The code has
   its own structure and never mirrors the original's functions. It names
   the document that describes the behaviour it implements
   ([../CONVENTIONS.md](../CONVENTIONS.md), section 3) and the formats it
   reads ([../formats/](../formats/)).

## Layers

```
apps/            the game (engstrom), the development viewer, the check tools
  │
play/            the race and the menus as played and shown: sessions, effects, sound, HUD, pause, replay and options screens
  │
frontend/        the menus' behaviour: moving between windows, menus, transitions, the flow file
game/            game logic: cars, races, opponents, career, arcade, HUD values
scene/           models, materials, effects, UI windows: turns assets into draw calls
input/           the game's actions and bindings, touch driving and gestures
net/             LAN and online sessions, mod catalogues over HTTPS
video/           movies and streamed sound decoded (FFmpeg)
  │
physics/         the vehicle, tyres, powertrain, collision
assets/          readers: .dat archives' contents, .ddt, .d8m, .pmd, .boh, .ui ...
audio/           the software mixer (voices: pitch, volume, pan) and streams
  │
core/            byte reader, archives, file layers (mods), config, jobs, logging, maths
──────────────── interfaces ────────────────
gfx::Device      textures, buffers, programs, draw calls
platform::       window, input devices, time, file paths
audio::Output    plays the mixer's frames
──────────────── backends ──────────────────
gfx/sdl_gpu      SDL3's GPU API: Vulkan, Metal, D3D12 (every target but the Vita)
gfx/vitagl       vitaGL with our own Cg shaders (the Vita)
platform/sdl3    SDL3 window, events, pads, wheels, touch (every target), with the phones' and macOS's folder pickers
audio/sdl3       SDL3 audio (every target)
```

A library uses only those below it. `game/` and `scene/` do not know each
other: `play/` puts them together.

SDL, Vulkan, Metal and vitaGL headers stay in the backends (and SDL's entry
point in the apps). A few files elsewhere need the system itself, each
behind its own plain header: threads and the Vita's folders in `core/`,
sockets in `net/`, the Windows registry in `play/game_install.cpp`, the
PS5's start-up in `apps/engstrom/main.cpp`. Do not add to them where an
interface will do.

Each layer is one library with its own `CMakeLists.txt`. The larger ones
are split into subfolders by area (namespaces stay one per layer:
`assets::`, `scene::`, `game::`):

| Folder | Subfolders |
|---|---|
| `assets/` | `car/` (models, cardefs, dynamics, hulls, parts), `career/` (crews, mates and challenges), `track/` (route files, collision, splines, atmosphere, intro cameras), `graphics/` (meshes, textures, materials, fonts), `effects/` (effect definitions, light flares), `audio/` (sound banks, engine tables), `frontend/` (UI windows, game text, arcade races, crews, records) |
| `scene/` | root: `Model`, GPU upload, environment maps; `car/`, `track/`, `city/` (free roam's joined districts), `effects/` (particles, flares, effect materials), `ui/` (UI screens, race map) |
| `net/` | root: sockets, HTTPS, mod catalogues; `lan/` (transport, session, remote cars), `online/` (accounts, server list, matchmaking) |
| `game/` | `race/` (session, cars, progress, track, replay, weather, parts, player input), `ai/`, `camera/` (chase, lens, intro), `audio/` (race and car sounds, effect sounds), `hud/`, `career/`, `arcade/`, `custom/` (custom race), `options/` |

The other layers are small and stay flat, `gfx/`, `platform/`, `audio/` and
`video/` with their backends in subfolders.

The user's folder (settings, controls, profile copies) is chosen once in
`platform/settings_folder.cpp`: `--settings`, a portable `user` folder,
else the backend's `defaultSettingsFolder()` (building.md, "Where Engstrom
keeps its files"). SDL3 gives the desktop folders and the phones' private
app storage; the consoles have a fixed folder each, e.g. the Vita's
`ux0:data/Engstrom/`.

## `gfx::Device`

Defined in `src/gfx/device.h`. It offers only what an OpenGL ES 2-class GPU
can do:

- textures: RGBA8, BC1 (DXT1), BC2 (DXT3), BC3 (DXT5), with all mip levels;
  2D or cube maps, and render cubes (cube maps frames can draw into);
- meshes: one fixed vertex format (`gfx::Vertex`: position, normal, colour,
  two UV sets; 44 bytes) and 16-bit indices, triangle lists only;
- stream meshes, refilled every frame (particles, flares, decals, skid
  marks), instead of a new mesh a frame;
- draw calls with a blend mode (opaque, alpha test, alpha blend, additive, sky),
  culling on/off, a model matrix, a texture with its sampler, an optional
  shadow map (second UV set), a tint, whether fog applies, a UV transform
  (scrolling, cells), and lines instead of triangles;
- per frame: camera, clear colour, an optional atmosphere (ambient, three
  directional lights, exponential fog), an optional environment cube map, the
  puddles' mirror texture, whether the frame is mirrored (culling flipped),
  and a target (the window, a face of a render cube, or a render texture);
- shadings for the game's material programs that need their own maths: car
  paint and glass, night buildings, tarmac, trees, water;
- `captureFrame()` to read the last frame back (screenshots, visual checks).

The scene layer adapts the game's data to this: it converts the eight
`.d8m` vertex layouts to `gfx::Vertex`, unrolls triangle strips into lists,
and swizzles 32-bit textures to RGBA. Backends therefore stay small.

The 36 material programs in `.pmd` files map onto `gfx::Shading` plus
parameters ([../formats/material-programs.md](../formats/material-programs.md);
what is still approximated: [rendering-audit.md](rendering-audit.md)). Each
backend has its own shaders: HLSL compiled ahead to SPIR-V, DXIL and Metal
source for SDL GPU ([building.md](building.md#shaders)), Cg compiled on the
console for the Vita. A new shading goes into both.

## Physics

The game simulates cars itself from `dynamic_*.txt`, and `src/physics/`
does the same ([../formats/car-dynamics.md](../formats/car-dynamics.md)):
the tyre model, the vehicle (rigid body, suspension, wheels, engine, clutch,
gearbox, ABS, ASR; RK4), and collision with the track (`.cld`) and other
cars. It steps at a fixed 60 Hz, the original's frame rate, whatever the
display's: the cars are drawn between steps. Handling is measured against
the original by the [fidelity check](fidelity.md).

## Input

The original binds actions through DirectInput 8 action mapping, which is
unreliable on modern Windows (see [../formats/controls.md](../formats/controls.md)).
The port keeps the game's vocabulary and replaces the device layer:

- **Devices** come from the platform backend. On SDL3: the gamepad API for
  controllers (XInput, DirectInput, RawInput, Windows.Gaming.Input and HIDAPI
  on Windows; evdev on Linux; GameController on macOS), the joystick API for
  wheels and pedals, and the haptic API for force feedback. Touch keys feed
  the same layer ([touch.md](touch.md)).
- **Actions** keep the names from `controls_dx9_*.txt` (`STEERING`,
  `THROTTLE`, `GEAR_UP`, ...), analogue or digital, with deadzones and
  one-shot behaviour. Game code only asks for actions.
- **Bindings** come from the user's own game files: `controls_dx9_e.txt`
  for the keyboard and generic game devices, `controls_xbox.txt` (the Xbox
  version's layout, with analogue triggers) for gamepads.

Implemented: `platform::Devices` (keys, SDL gamepads, other joysticks),
`Window::rumble`, `platform::ForceFeedback` (SDL haptic: spring, damper,
constant, square and triangle effects in numbered slots, overall gain),
`Window::settingsFolder`, `src/input/` (`parseControls`, `input::Actions`
per player seat, user bindings files in TOML or the game's syntax, by
default `controls.toml` in the settings folder), `inputcheck` (`--ffb` test pattern),
`tests/input_test.cpp`, and the viewer's `drive` mode.

Force feedback follows the game's design
([../formats/force-feedback.md](../formats/force-feedback.md)): conditions
(a spring and a damper), a constant and periodic effects (square jolts, a
triangle rumble), each in a slot updated in place every frame, from the
player's car (`game::WheelFeedback`); a pad gets two motors from the same
car (`game::padRumble`).

## Sound

The port mixes in software (`audio::Mixer`: pitch, volume and pan per voice;
the game code works out positional sound as the original does), and a backend
only plays the result (`audio::Output`). So every platform sounds the same,
and a target needs no more than an output. Music, speech and movie sound are
decoded by FFmpeg as they play (`audio::Stream`). The original's EAX reverb
is left out ([../formats/audio-banks.md](../formats/audio-banks.md#reverb)).

## The apps

`src/apps/engstrom` is the game: `main` starts it, `front_end` runs the
windows, and each group of screens has files of its own (`career_*`,
`lan_*`, `online_*`...). `front_end.cpp` has grown too large:
put new screens in their own files.

`src/apps/viewer` is the development front end: one mode per job (`car`,
`track`, `drive`, `race`, `replay`, `ui`; `viewer help`). Its own files are
the command line (`options`), finding the install (`startup`), the frame
loop (`main`), captures and debug drawing (`frame_recorder`,
`collision_overlay`, `orbit_camera.h`). The race itself is the game's, from
`src/play/`:

| File | Role |
|---|---|
| `track_session` | a track or race loaded and run: the scene, the session, the frame |
| `race_driver.h` | the race: session, player input, recording and replay |
| `race_opening` | the track intro, the grid sweep, the caption |
| `race_screen` | the UI window, race map and HUD (or the debug HUD) |
| `race_sound` | the race's audio |
| `track_effects` | the track's effects: weather and placed particles, leaves, the sun and lamp flares |
| `car_visuals` | the cars' effects: shadows, neon, headlight beams, skid marks, tyre smoke, light flares |

The check tools draw nothing: `racecheck` (all 75 arcade races),
`replaycheck` (recorded races and the fidelity check), `careercheck` (saves
and simulated careers), `challengecheck`, `assetcheck` (every file parsed),
`soundcheck`, `inputcheck`; `gfxcheck` draws test scenes on a device.

## Build

- C++17, CMake ≥ 3.24, Ninja.
- Libraries (SDL3, zlib, toml++, zstd, Mbed TLS, stb_truetype) are fetched
  by CMake (`cmake/Dependencies.cmake`); FFmpeg is built once per target
  (`tools/build_ffmpeg.sh`).
- Options: `ENGSTROM_GFX=sdl_gpu|vitagl`, `ENGSTROM_PLATFORM=sdl3`,
  `ENGSTROM_AUDIO=sdl3`.
- No game data or original code in the repository; the apps read the user's
  own Juiced folder.

## Open questions

- PS4: which Vulkan driver to use, and an SDL3 platform backend for it.
- The Vita's frame rate, limited by the CPU's cost per draw
  ([vita.md](vita.md)).
- A reverb of our own in place of EAX.
