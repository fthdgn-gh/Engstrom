# Port architecture

How the Engstrom port is organised. The goal is a native game on many
devices: Windows, Linux and macOS (x86-64 and ARM) first; then the
PlayStation Vita, iOS and Android (with an on-screen controller), PS4 and
PS5; the PSP as a stretch goal if the Vita runs well. Status: the layers
below exist with one backend each (SDL3); the apps are a car and track
viewer and an arcade race (see [building.md](building.md)).

## Targets

| Target | CPU, memory | Graphics | Notes |
|---|---|---|---|
| Windows, Linux, macOS | x86-64, ARM64 | Vulkan, Metal, D3D12 (SDL GPU) | The development targets |
| iOS, Android | ARM64 | Metal, Vulkan (SDL GPU) | Touch: an on-screen controller feeding the action layer; the user's game files under the platforms' storage rules |
| PlayStation Vita | 32-bit ARM, 512 MB | GXM (vitaGL, or Vulkan through vkvita) | The design floor for the full game |
| PS4, PS5 | x86-64 | Their own APIs | Platform and graphics backends of their own |
| PSP (stretch) | MIPS 333 MHz, 32–64 MB | Fixed-function (GU) | Needs converted, reduced assets; only if the Vita runs at a good frame rate |

## Principles

1. **Game code never sees a platform.** Game logic, formats and scene code
   use only standard C++ and our own interfaces. Platform and GPU code lives
   behind two small interfaces, `platform::` and `gfx::`.
2. **Backends are swappable.** Each interface has one backend per platform,
   selected at build time with CMake options: graphics (`gfx::Device`), the
   platform (window, events, devices, paths), input devices, file access
   (`core::GameFiles`) and the sound output (`audio::Output`). Adding a target means
   adding backends, not touching game code.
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
5. **The original game is the reference.** Each module names the original
   functions it replaces (see [../CONVENTIONS.md](../CONVENTIONS.md)) and
   the formats it reads (see [../formats/](../formats/)).

## Layers

```
apps/            viewer, later the game itself
  │
play/            the race as played and shown: driver, effects, race sound, HUD, results, replay and pause screens
frontend/        the menus' behaviour: moving between windows, menus, input, transitions, the flow file
  │
game/            game logic: cars, races, HUD values
  │
scene/           models, materials, cameras: turns assets into draw calls
  │
assets/          readers: .dat archives, .ddt, .d8m, .pmd, .boh, .ui ...
  │
audio/           the software mixer (voices: pitch, volume, pan)
  │
core/            byte reader, logging, virtual file system, maths
──────────────── interfaces ────────────────
gfx::Device      textures, buffers, programs, draw calls
platform::       window, input, time, file paths
audio::Output    plays the mixer's frames
──────────────── backends (one per target) ─
gfx/sdl_gpu      SDL3 GPU API: Vulkan (Linux), Metal (macOS), D3D12 (Windows when Vulkan is missing; SDL_GPU_DRIVER)
gfx/gles2        later: OpenGL ES 2 / vitaGL (Vita), or SDL GPU on vkvita
platform/sdl3    SDL3 window, events, gamepads (desktop, iOS, Android)
platform/vita    later: Vita SDK (or SDL on Vita)
audio/sdl3       SDL3 audio (every target SDL runs on)
later            consoles' own platform and graphics backends; touch controls
```

Only `gfx/*`, `platform/*` and `audio/sdl3` include SDL, Vulkan, vitaGL or OS headers.

Each layer is one library with its own `CMakeLists.txt`. The larger ones
are split into subfolders by area (namespaces stay one per layer:
`assets::`, `scene::`, `game::`):

| Folder | Subfolders |
|---|---|
| `assets/` | `car/` (models, cardefs, dynamics, hulls, parts), `track/` (route files, collision, splines, atmosphere, intro cameras), `graphics/` (meshes, textures, materials, fonts), `effects/` (effect definitions, light flares), `audio/` (sound banks, engine tables), `frontend/` (UI windows, game text, arcade races, crews, records) |
| `scene/` | root: `Model`, GPU upload, environment maps; `car/`, `track/`, `effects/` (particles, flares, effect materials), `ui/` (UI screens, race map) |
| `game/` | `race/` (session, cars, progress, track, replay, weather, parts, player input), `ai/`, `camera/` (chase, lens, intro), `audio/` (race and car sounds, effect sounds), `hud/` |

`core/`, `physics/`, `input/`, `audio/`, `gfx/` and `platform/` are small
and stay flat (backends in their own subfolders).

The user's folder (settings, controls, profile copies) is chosen once in
`platform/settings_folder.cpp`: `--settings`, a portable `user` folder,
else the backend's `defaultSettingsFolder()` (building.md, "Where Engstrom
keeps its files"). SDL3 gives the desktop folders and the phones' private
app storage. A console backend returns its save data area, e.g. the Vita's
`ux0:data/Engstrom/` (homebrew) or the PS4's and PS5's save data mount,
and the game's own files sit under their storage rules too (Targets).

## `gfx::Device`

Defined in `src/gfx/device.h`. It offers only what an OpenGL ES 2-class GPU
can do:

- textures: RGBA8, BC1 (DXT1), BC2 (DXT3), BC3 (DXT5), with all mip levels;
  2D or cube maps, and render cubes (cube maps frames can draw into);
- meshes: one fixed vertex format (`gfx::Vertex`: position, normal, colour,
  two UV sets; 44 bytes) and 16-bit indices, triangle lists only;
  meshes are cheap to make and destroy every frame (effects, decals and
  flares do): the SDL GPU backend batches a frame's uploads and recycles
  small buffers (`src/gfx/sdl_gpu/gpu_buffers.*`);
- draw calls with a blend mode (opaque, alpha test, alpha blend, additive),
  culling on/off, a model matrix, a texture with its sampler, an optional
  shadow map (second UV set), a tint, whether fog applies, a UV transform
  (scrolling, cells), and lines instead of triangles;
- per frame: camera, clear colour, an optional atmosphere (ambient, three
  directional lights, linear fog), an optional environment cube map, the
  puddles' mirror texture, whether the frame is mirrored (culling flipped),
  and a target (the window, a face of a render cube, or a render texture);
- shadings for the game's material programs that need their own maths: car
  paint and glass, night buildings, tarmac, trees, water;
- `captureFrame()` to read the last frame back (screenshots, visual checks).

The scene layer adapts the game's data to this: it converts the eight
`.d8m` vertex layouts to `gfx::Vertex`, unrolls triangle strips into lists,
and swizzles 32-bit textures to RGBA. Backends therefore stay small.

The 36 material programs in `.pmd` files will map onto a handful of shader
variants plus parameters. Each backend ships its own shaders (HLSL compiled
for SDL GPU; GLSL ES or Cg for the Vita).

## Physics (in progress)

The game simulates cars and props itself from `dynamic_*.txt`
([../formats/car-dynamics.md](../formats/car-dynamics.md)). `src/physics/`
ports it from the decoded code, with tests: the tyre model, the vehicle
(rigid body, suspension, wheels, engine, clutch, gearbox, ABS, ASR; RK4 at a
fixed 60 Hz, the original's frame rate) and ray casts against the track's
`.cld` collision. The viewer's `drive` mode drives it. Next: body contacts,
walls and other cars (`.ocd`), surfaces, then upgrades (turbo, nitro).

## Input

The original binds actions through DirectInput 8 action mapping, which is
unreliable on modern Windows (see [../formats/controls.md](../formats/controls.md)).
The port keeps the game's vocabulary and replaces the device layer:

- **Devices** come from the platform backend. On SDL3: the gamepad API for
  controllers (XInput, DirectInput, RawInput, Windows.Gaming.Input and HIDAPI
  on Windows; evdev on Linux; GameController on macOS), the joystick API for
  wheels and pedals, and the haptic API for force feedback. A Vita backend
  feeds the same layer from the Vita's input API.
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

## The viewer

`src/apps/viewer` is the development front end: one mode per job (`car`,
`track`, `drive`, `race`, `replay`, `ui`; `viewer help`), and the place
where the layers are put together, as the game executable will later do.
Its parts:

| File | Role |
|---|---|
| `options` | the command line: modes, option groups, help |
| `startup` | the install (`--game`, remembered), mods, the arcade race or replay, the weather preset |
| `main` | loading the car or track, the cameras, the frame loop, captures |
| `race_driver.h` | the race: session, player input, recording and replay |
| `race_opening` | the track intro, the grid sweep, the caption |
| `race_screen` | the UI window, race map and HUD (or the debug HUD) |
| `race_sound` | the race's audio and `--record-audio` |
| `track_effects` | the track's effects: weather and placed particles, leaves, the sun and lamp flares |
| `car_visuals` | the cars' effects: shadows, neon, headlight beams, skid marks, tyre smoke, light flares |
| `frame_recorder`, `collision_overlay`, `hud`, `pixel_font`, `orbit_camera.h` | captures, debug drawing, the orbiting camera |

## Build

- C++17, CMake ≥ 3.24, Ninja.
- SDL3, zlib and toml++ fetched by CMake (`FetchContent`) when not installed on the system.
- Options: `ENGSTROM_GFX=sdl_gpu|gles2`, `ENGSTROM_PLATFORM=sdl3|vita`.
- No game data or original code in the repository; the viewer takes the path
  to the user's Juiced install as an argument.

## First milestone: model viewer (done)

`viewer car 350z` opens a window and draws the car: `.boh`
hierarchy, `.d8m` meshes (LOD 0), `.pmd` materials, `.ddt` textures, with an
orbit camera. Anything that looks wrong points at a format detail to fix in
`docs/formats/` (the viewer found that `.d8m` groups are triangle strips).

It mounts the stock parts and wheels from `cardefs.txt` and paints the body
(the car's own colour, or a palette paint with `--paint n` / the P key).
Car glass and paint follow their decoded program classes and shaders
(fresnel opacity, metallic highlight, pearlescent shift, environment
reflection of the game's `garage_env` cube map); scratches and flake noise
are still missing, and most other programs are approximated by blend mode
only.

## Second milestone: track viewer (first pass done)

`viewer track "Campbell Hills" [--route n]` draws a route:
the `.tdf` names the layers, `.d8g` objects are placed by their instance
matrices, materials come from the route's material table and textures from
the `.d8t` pool ([docs/formats/track.md](../formats/track.md)). `--time
morn|noon|eve|night` and `--weather Wet` pick the state: which layers show, the
baked shadow maps, the sky (clouds, stars, moon from `.dlh`) and the
atmosphere (`.atm`), whose three lights, ambient and fog light the scene
with the game's Standard Opaque formula. With a car (`viewer track ...
--car 350z`) the car stands on the route's pole position and reflects a
cube rendered from the track around it. Overhead wires are drawn as lines;
water, sea and signs scroll and animate (`Model::update`). Since added: the
sky gradient and sun, dynamic objects and lights, tree wind; some programs'
other effects are still missing ([rendering-audit.md](rendering-audit.md)). One draw call per instance (3,192 for Campbell Hills
R1) is fine for a viewer; the game proper will want batching.

## Third milestone: an arcade race (first pass done)

`viewer race <n>` runs arcade race `n` from
`arcaderaces.txt` ([../formats/game-modes.md](../formats/game-modes.md)): its
track, route, time of day and weather, the player's car in the race's paint
and the opponents' cars on the grid, a countdown, laps and positions on the
log, and the finish. `src/game/` holds the race: `RaceSession` (every car on
the game's physics at a fixed 60 Hz), `RouteLine` (progress along the racing
line), `PlayerInput` (the game's input shaping) and `AiDriver`, the
opponents' driving as the game does it ([../formats/opponents.md](../formats/opponents.md)). `racecheck` runs all 75 races without
graphics; every car finishes every race. Since added: walls and car-to-car
contact, the game's AI, the HUD, sound and the front end (see the
[roadmap](../ROADMAP.md)).

## Open questions

- Anti-aliasing: the original's is plain hardware multisampling of the
  window's back buffer, its level from the registry's `Antialiasing`
  (JuicedConfig's "Quality Level n", 0 off; no in-game option). Its
  `Antialias` and `AntialiasZBuf` materials are never used. Every
  off-screen target is single-sampled, so a frame drawn through the scene
  texture (depth of field, motion blur, light flares, the intro's cut) has
  no anti-aliasing on its 3D; whether light flares (on by default) send
  every race frame that way is open. Plan: MSAA as a port option.

- Metal shaders for macOS: SDL_shadercross is needed to match SDL's Metal
  binding layout (SPIR-V and DXIL are produced with `dxc` today).
- Vita: vitaGL (OpenGL ES 2 + Cg), direct GXM, or vkvita (an experimental
  Vulkan driver for the Vita), which might let the SDL GPU backend run
  there as it is, if it covers the Vulkan features SDL GPU needs; SDL on Vita
  for the platform layer or the Vita SDK directly. Decided when we get there;
  the interfaces above are meant to fit any of them.
- Mobile: where the user's game files live (Android's scoped storage, the
  iOS sandbox) and how they are picked; `core::GameFiles` reads through
  whatever the platform provides.
- The on-screen controller: a touch device for the action layer, with the
  layout and the game's analogue actions (steering, pedals) on touch.
- Audio: the port mixes in software (`audio::Mixer`: pitch, volume, pan per
  voice; positional sound computed by the game code from the original's
  DirectSound3D settings) and a backend only plays the result
  (`audio::Output`, SDL3 audio on every target SDL runs on; a console's own
  where it does not). The same sounds on every platform, and nothing more
  to port per target than an output. The game's EAX reverb is silent
  on today's PCs (formats/audio-banks.md, "Reverb"); an optional reverb
  would be our own effect, later.
- Music and speech are WMA in ASF files (`.dsb`): how the port decodes them
  (FFmpeg, or a one-off conversion) is decided when they are ported.
