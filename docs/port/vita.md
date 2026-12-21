# The PS Vita (homebrew)

Engstrom's PS Vita build is in progress: the game runs on the console
through vitaGL (see "The vitaGL backend"), with sound, music and movies;
a race runs at 15-23 fps for now. The first route, SDL_gpu on vkvita, still
builds.
It is homebrew for a Vita with HENkaku/Ensō, made with the open VitaSDK;
Sony's own SDK is for licensed studios, which a GPL project cannot use.

## How it is built

On Linux, WSL or macOS with VitaSDK installed (`~/vitasdk`, or `VITASDK`
set). The vitaGL build (the default) needs these VitaSDK packages, which a
fresh SDK does not have:

```sh
vdpm install sdl3 vitaGL vitaShaRK libmathneon SceShaccCgExt
```

and FFmpeg for the Vita, built once into `build/deps/ffmpeg-vita` by
`tools/vita/build_ffmpeg.sh`. Then `tools/vita/build.sh engstrom.vpk-vpk`
makes the game's VPK, `build/vita/src/apps/engstrom/engstrom.vpk`. On GitHub
the `vita` job of `.github/workflows/build.yml` builds it in VitaSDK's image
(`vitasdk/vitasdk`, 2026.08) without the developer tools; its artifact is
`engstrom-<version>-vita`.

The vkvita route builds its own dependencies:

1. `tools/vita/build_deps.sh` builds the graphics dependencies once into
   `~/engstrom-vita-deps/prefix`, at the revisions in `tools/vita/pins.sh`:
   - **vkvita**: Vulkan 1.0 over the Vita's GXM. SPIR-V shaders are
     translated to Cg and compiled on the console (see "Shaders" below);
   - **SDL3** with vkvita's patch, which gives SDL's Vita video driver
     Vulkan, so SDL_gpu's Vulkan backend runs on vkvita unchanged. The patch
     is made against SDL's main branch, so the pin is a main snapshot (3.5.0
     in development), not a release.
2. `tools/vita/build.sh [target...]` configures the tree with VitaSDK's
   toolchain (`cmake/vita/vita.cmake`) into `build/vita/` and builds VPKs.
   A VPK's target is `<app>.vpk-vpk`; the default is `gfxcheck.vpk-vpk`.

`cmake/vita/vita.cmake` holds what the console needs at link time: SDL3
from the prefix (never VitaSDK's own, which has no Vulkan), vkvita after
SDL, pthread linked whole (libstdc++ only turns threads on when it is), and
the extended memory budget for every VPK.

`tools/vita/probe/` is a separate small program that reports what the
console gives a C++ program (`tools/vita/build_probe.sh`).

## Players need

- `libshacccg.suprx` in `ur0:data/` (Sony's shader compiler, extracted on
  their own console; most vitaGL ports need it too). Once compiled, shaders
  are cached in `ux0:data/vkvita/shaders/`; a release can ship them so
  players need no compiler.
- The game's files in `ux0:data/Engstrom/` (or `uma0:`, `imc0:`), which is
  also where Engstrom keeps its own (settings, log).

## What the console gives

Measured on a PS Vita with `tools/vita/probe` and `gfxcheck` (2026-11-28):

- **CPU**: three cores for an application (the fourth is the system's),
  333 MHz at start. Engstrom raises CPU to 444, bus to 222, GPU to 222 and
  its crossbar to 166 MHz when its window opens; the GPU starts at 41 MHz,
  and without this a light scene ran at 36 fps instead of 60. A clock that
  is already higher (an overclocking plugin's) is left alone.
- **Memory**, with the extended budget (`ATTRIBUTE2=12`): about 356 MiB of
  main memory, 112 MiB of video memory (CDRAM) and 26 MiB physically
  contiguous. The C heap is one block taken at start: 128 MiB unless the
  program sets `_newlib_heap_size_user` (gfxcheck takes 192 MiB, which
  leaves the kernel ~160 MiB for GXM and vkvita).
- **Standard library**: C++20 with GCC 15; `std::filesystem`, threads,
  `<format>` work. `std::filesystem::remove_all` and `space` do not: a
  folder has to be listed first, then emptied.
- **Floating point**: `sinf`, `cosf`, `atan2f`, `powf`, `sqrtf` give the
  same bits as on Windows for the values checked.
- Engstrom's folders: `ux0:data/Engstrom/` for its own files, the game's
  looked for there first.

## Shaders

The console compiles Cg at run time (`SceShaccCg`), and that compiler fails
with "fatal internal error", or crashes, on some shaders that are valid
everywhere else. What it cannot take, and how the shaders avoid it:

- **One large shader for every shading kind**: `model.hlsl`'s fragment
  shader is compiled once per `gfx::Shading` kind (`ENGSTROM_SHADING`), each
  carrying only its own code; pipelines are made when a draw first needs
  one. A kind that still fails is logged and its draws are left out.
- **A texture read in a loop in a vertex shader**: the flares' occlusion
  test is compiled only into their own vertex shader (`ENGSTROM_OCCLUSION`).
- **Integer bit operations** (`<<`, `&`): written as comparisons and float
  arithmetic.

The first compile of a shader takes 1 to 8 seconds on the console; after
that it comes from the cache in a few milliseconds. The compiler also needs
free memory: during a track's load (~90 MiB of main memory left) it failed,
then crashed, on shaders it compiles at the start with no trouble. So on the
Vita the device compiles every shader when it is made (`kCompileShadersFirst`),
and `tools/vita/cgcheck` compiles a list of Cg files on the console to tell a
shader the compiler cannot take from one it could not take there and then.

## What vkvita cannot do, and what Engstrom does instead

- **Drawing into a cube map's faces** (the cars' reflections): our patch,
  `tools/vita/patches/vkvita-cube-targets.patch` (applied by
  `build_deps.sh`), lets vkvita draw into a face directly: GXM renders into a
  swizzled colour surface at the face's memory, which is how cube maps are
  stored, and the face is cleared by a quad inside the scene instead of on
  the CPU (which waited for the GPU first). No copies.
- **Sampling a depth buffer** (the flares' occlusion test): the flares take
  the game's own path for graphics cards without occlusion queries, at full
  strength and depth-tested ([effects.md](../formats/effects.md), "Light
  flares").
- **Blits run on the CPU**: the frame reaches the screen through the
  present pass (a fullscreen draw) instead.

Neither changes how the game plays.

## Controls

The Vita has no L2 / R2 and no stick clicks. Its own presets, offered on
the Vita only (`targets` in `config/controls.toml`): **PS VITA**, the
default (`config/defaults/vita.toml`), throttle and brake on R and L as most
Vita racers have them (Need for Speed Most Wanted, ModNation Racers, the
homebrew ports), and **PS VITA BUTTONS**, on Cross and Square (Ridge
Racer, F1 2011). The actions a Vita racer does not have go on the right
stick: down look back, up horn, right / left gear up / down. The pad shows
the PlayStation symbols: SDL gives the Vita's controls no type, and on the
Vita an untyped pad counts as a PlayStation one.

## Our patches to vkvita

`tools/vita/build_deps.sh` applies `tools/vita/patches/vkvita-*.patch` to
the pinned vkvita. Each fixes something Engstrom ran into; the first four
are meant to go upstream once tested further.

| Patch | What it does |
|---|---|
| `vkvita-morton-order.patch` | GXM's swizzle (Z order) has y in the even bits and x in the odd ones, as Vita3K's texture converter has it; the other way round, square compressed textures and cube maps came out transposed and non-square ones scrambled in 4x4 blocks |
| `vkvita-cube-targets.patch` | Cube map faces as render targets: GXM draws into a swizzled colour surface at the face |
| `vkvita-patcher-memory.patch` | The shader patcher's pools 1 MiB (fragment), 512 KiB (vertex), 256 KiB (buffer) instead of 64 KiB each: every pipeline's blend state is a fragment program of its own (`0x805B0024` without) |
| `vkvita-quad-clears.patch` | Colour targets cleared by a quad in their scene, not by a transfer or the CPU, which first waited for the whole GPU when the last frame still sampled the image |
| `vkvita-shader-retry.patch` | A shader the compiler fails on is tried again at lower optimisation levels, the compiler restarted (a safety net) |

The device also turns on vkvita's shader cache and `fast_transfers` (no GPU
wait before the copies it runs on the CPU): every upload goes to a buffer or
texture SDL has cycled away from what the GPU still reads.

## A draw's cost: vkvita against vitaGL

A race is ~2,100 draws a frame. Through SDL_gpu and vkvita a draw costs
~80 us of CPU (2026-11-29, race 1): ~40 recording (SDL_gpu's Vulkan
backend, vkvita's command recording) and ~40 replaying (vkvita: state ~5,
uniforms ~20-25, the GXM draw ~3-10). That is ~170 ms a frame, 3-5 fps,
with the game's own work (physics ~9 ms for 6 steps) small beside it.

`tools/vita/glbench` (built by `tools/vita/build_glbench.sh`) draws the same
shape through vitaGL: 60-triangle draws, Engstrom's uniform sizes (26 + 28
vectors), two of 300 textures each. CPU time to issue a frame's draws:

| Case | Per draw | Frame |
|---|---|---|
| 2,000 draws, own uniforms and textures | 18.1 us | 36.5 ms |
| 2,000 draws, own uniforms only | 7.5 us | 23.8 ms |
| 2,000 draws, own textures only | 4.5 us | 16.7 ms |
| 2,000 draws, nothing changed | 2.5 us | 16.7 ms |
| 500 draws, own uniforms and textures | 8.5 us | 16.7 ms |

So vitaGL replays a draw for ~18 us where vkvita takes ~40 (part of the
~40 us recording is Engstrom's own draw() and stays). Not yet measured: our
real shaders, their ~35 named uniforms a draw (glbench sets 2 arrays), the
program and blend changes (~500 a frame in a race), and why 2,000 draws
cost more each than 500 (the two changes alone add up to ~9.5 us). A patch
feeding vkvita's uniforms in runs (one lookup per binding, one memcpy per
run) made no measurable difference and was dropped. Cg shaders go to vitaGL as
`GL_CG_VERTEX_SHADER_EXT` / `GL_CG_FRAGMENT_SHADER_EXT`: the plain kinds are
GLSL to it, compiled only at link time and reported compiled till then.

### Our shaders on the GPU (vglcheck)

`tools/vita/vglcheck` (built by `tools/vita/build_vglcheck.sh`, with the
shaders as Cg in `ux0:data/vglcheck/`) runs Engstrom's translated shaders
through vitaGL beside VitaSDK's own SDL3 (2026-11-29). 500 draws of 60
triangles, one program, per-draw uniforms:

| Shaders | 5 x 3 px quads | 29 x 16 px | 96 x 54 px |
|---|---|---|---|
| trivial vertex + trivial fragment | 16.7 ms (vsync) | 16.7 ms | 16.7 ms |
| model vertex + trivial fragment | | 16.7 ms | |
| trivial vertex + Unlit | | 59 ms | |
| model vertex + Unlit | 16.7 ms | 62 ms | |
| model vertex + Textured | | 93 ms | |
| model vertex + Tarmac | 22 ms | 106 ms | 265 ms |
| model vertex + Tree | | 88 ms | |

The CPU issues these draws for 6-13 us each. The time is the GPU's, and it
grows with the pixels: the translated fragment shaders cost ~100-200 ns a
pixel (Tarmac: 2.6 Mpx in 258 ms). Even Unlit carries the whole
uber-shader (fog, alpha rules, debug views, the clip ellipse: branches on
uniforms, all in full precision), and a race frame shades a few times the
screen's 522k pixels. So the Vita needs fragment shaders of its own, one
per shading kind with only that kind's work, as short as the game's own
SM2 programs. The vertex shader is not the problem.

The Vita's own fragment shaders (`src/gfx/vitagl/shaders`: only their
kind's work, colour in half precision, fog one `exp` switched by a factor,
no per-pixel clip ellipse or debug views) against the translated ones, 500
draws (frame time; 16.7 ms is the display's):

| Kind | 29 x 16 px, translated | Vita's | 96 x 54 px, translated | Vita's |
|---|---|---|---|---|
| Unlit | 61.6 ms | 16.5 ms | 136.9 ms | 16.7 ms |
| Textured | 93.2 ms | 18.6 ms | 218.0 ms | 20.5 ms |
| Tarmac | 107.2 ms | 34.4 ms | 267.0 ms | 49.9 ms |

Compiled on the console in 0.24, 0.36 and 0.74 s (the translated ones 1-4
s). So the vitaGL backend gets shaders of its own, one per kind.

Also found:
- SDL3 3.4.20 (VitaSDK's) runs beside vitaGL: video, a window, gamepads, an
  audio stream. So the vitaGL build needs neither vkvita nor our SDL.
- `vglInitExtended` returns false although everything after it works.
- Matrices uploaded raw (`glUniform4fv`) or with `glUniformMatrix4fv` land
  the same, and the picture is not flipped.
- A cube map face attached to a framebuffer is always drawn into +X,
  whichever face is named: cube targets need a workaround (a 2D target
  copied into the face).
- The depth checks disagreed between two runs; to be settled in gfxcheck.

## The vitaGL backend

`src/gfx/vitagl` (the Vita's default, `ENGSTROM_GFX=vitagl`; the vkvita
route still builds with `ENGSTROM_VITA_GFX=sdl_gpu tools/vita/build.sh`).
SDL3 is VitaSDK's own, for the window, input and sound; vitaGL draws.

- **Shaders**: `shaders/model_vertex.cg`, `model_fragment.cg` (one program
  per variant: the shading kind, alpha test, atmosphere, BuildingOpaque,
  the clip ellipse, as defines), `present.cg` (the brightness ramp). They
  are compiled on the console when first used (0.2-0.7 s each). Cg words to
  avoid as names: `row`, `column` (the compiler only says "fatal internal
  error" through vitaGL; `programs.cpp` asks vitashark again for the
  message). Uniforms go only when their values changed.
- **Cube maps are atlases** (3 x 2 faces in one 2D texture): vitaGL cannot
  draw into a cube's face. The fragment shader finds the face.
- **Off-screen frames are drawn upside down**, so render textures keep
  Direct3D's row order (vitaGL's framebuffers put GL's bottom row first).
- **Mipmaps**: a texture whose sides are powers of two gets its whole
  chain, written by the backend into one block of GPU memory
  (`vglForceAllocAligned`) and handed to vitaGL as it is
  (`vglSetupTexture`). Compressed levels are swizzled by vitaGL's own
  `SwizzleTexData64Bpp` / `128Bpp` (in `libvitaGL.a`, not its header) and
  follow each other at vitaGL's offsets (a level under 4 pixels takes one
  block); RGBA8 chains are linear, rows padded to 8 pixels, and end where a
  side reaches 1, as vitaGL lays out the chains it makes. Other sizes, and
  textures when the memory runs out, keep their first level. vitaGL's own
  uploads failed: handed over a level at a time it grew the chain so that
  the larger levels came out black (near surfaces black, far ones right),
  `glGenerateMipmap` scrambled compressed textures, and levels below a 4 x 4
  block crashed the upload (2026-11-29). gfxcheck's floors show each level
  in its own colour (red nearest, then green, blue, yellow...). **Open:**
  proven on the console.
- `vglInitExtended` leaves 32 MiB of main memory to others; the C heap is
  128 MiB (96 until 2026-12-05, when a career race ran out of it: the menus
  before it left 41 MiB in use, the grid walk's car models among them, now
  let go as a race loads; since then the car menu's showroom too, ~4 MiB of
  textures) (the pools hold the textures: ~140 MiB main, ~50 MiB CDRAM free in
  a race).

First race (2026-11-29, Circuit Engstrom R1, 6 cars): ~10 fps (3-5 on
vkvita): ~50 ms recording ~2,000 draws (~25 us each, of which vitaGL's
own ~10), ~27 ms the cars' reflection cube, physics ~7.5 ms for 6 steps.
Sound works (VitaSDK's SDL3).

### Measuring (2026-11-29)

`tools/vita/build.sh --profile` builds `build/vita-profile`, whose device
times each draw in parts (`src/gfx/vitagl/draw_profile.h`) and, once a race
is on, cycles probes every 10 s: normal, draws clipped to one pixel, no
draws at all (the screen is black under the last two). The menus log a
frame line too, with the busiest `core::Sections` (named timings).

What the measurements settled:
- The CPU is the limit, not the GPU: clipping every draw to a pixel saved
  nothing (changing the scissor every draw costs vitaGL ~8 us more).
- vitaGL's own share is ~7 us a draw. VitaSDK builds vitaGL without its
  vertex layout cache; built with it (same commit) it was no faster.
- Engstrom's share went from ~13 to ~9.5 us a draw (with the profiler's
  ~2 us): textures bound only on the units the program samples, no sampler
  changes on the one-colour stand-ins, vectors for the lookups, uniforms
  compared as floats (newlib's memcmp goes a byte at a time). Sending the
  changed uniforms (~1.8 `glUniform4fv` a draw) is ~4.7 us of what is left.
  A race now runs 15-23 fps.
- About 1/3 of a race's draws (~700) are the reflection cube's.
- The menus' movies: a window asked for its movie every frame, and without
  one (no FFmpeg yet) the card was searched every frame (~90 ms). Movie
  frames cost decode 7-17 ms (THQ, 1024 x 768: ~30), RGBA 2-5, upload 2-3:
  vitaGL's `glTexSubImage2D` moves a texture drawn in the last frames to
  new memory first (two copies of it), so updated textures take turns and
  are written straight into their memory (`vglGetTexDataPointer`).
- FFmpeg (`tools/vita/build_ffmpeg.sh`): enums as ints (VitaSDK's compiler
  makes them short, FFmpeg's option tables write them as ints), `file:`
  URLs (`ux0:` reads as a protocol), and a patch dropping the transforms'
  static tables above 2^16 points (~18 MiB of `.bss`, allocated whole on the
  Vita). The link needs `__sce_headroom` (`cmake/vita/vita.cmake`).
- Sound is streamed (`audio::Stream`, `audio::Feeder`): a soundtrack track
  decoded whole was ~40 MB, more than a race leaves of the heap, and a
  movie's sound decoded whole stalled its start (the intro: 7.7 s).

### Speed (2026-12-04)

A race frame on the Vita's 1 December log: 60-70 ms (14-17 fps), of which
the car's reflection cube 17-21 ms, the track 19-29, the effects 8-11, the
HUD 4.6, the cars 4.2; recording 2,150-2,950 draws, ~15 us each. The CPU
is the limit, so the draws are the target: 30 fps is 33 ms, about half.
The frame line now counts the draws per part (`draws a frame:`); the same
race on Windows with the Vita's settings (an arcade race, 6 cars) draws
the reflection 320-490, the track 360-660, the cars 313 (~50 a car), the
HUD ~90, the effects ~25.

- `config/limits/<target>.toml` (`play::TargetLimits`, read every run,
  not only on the first like `config/defaults`): what a small target draws
  less of whatever the options say. The Vita's reflection cube draws one
  face a frame, in turn (LOW's three: 324-494 draws a frame there, one:
  108-157).
- A wet race (West Anderson, 4 cars, 2026-12-04): 8-9 fps, the cube down
  to ~5 ms, but the cars' particles ~37 ms a frame: the wheels' spray, at
  the game's detail factor 8 (4 x its points). The Vita takes the game's
  own lower factor, 1 (`[effects] detail`; the factor is the game's
  command-line option too): on Windows the cars' particles went from 2.0 ms
  to 0.1 ms. That race's draw time also had ~35 ms that no part claims
  (the GPU's wait, or the frame's start: **open**).
- The track's objects sharing their state are merged on every target, their
  shadow maps packed into pages ([track.md](../formats/track.md) "Merged
  draws"): on Windows, the arcade race's track draws 170-290 a frame instead
  of 360-660. On the Vita, merging alone (before the pages) took the wet
  race to 20-23 fps (track 7.5-14 ms) and the first career race (dry, 2
  cars) to 29-31 fps.
- The car paint's flake noise (the reflection's jitter) is left out: unseen
  at 960 x 544, it cost a second texture and a dependent read in every paint
  draw (the cars' draw time a frame up 1-4 ms, 2026-12-09).
- Geometry rebuilt every frame (particles, flares, screen drops, ground
  decals, projected shadows, skid marks) refills one stream mesh each
  (`gfx::Device::createStreamMesh`): vitaGL drew each from a new buffer,
  ~50 allocations and frees a frame at ~68 us each. A stream mesh stays in
  main memory and draws from client arrays, which vitaGL copies into its
  circular per-frame pool. The wet race's effects: ~11.5 to ~9.5 ms.
- Next, by size: the track's draws (objects sharing a material merged), the
  cars' (~50 draws a car), the HUD's.

Seen on the console only (2026-12-04, open):
- West Anderson's distant hills drawn black with whole pieces missing
  (straight-edged gaps showing the sky). Windows draws them whole at the same
  spots, also with depth clipping on and with only the smallest mip levels;
  the Vita without its mip chains still shows it.
- The cars' lit lamp meshes did not show (the PS5 too). The same was found on
  Windows for many cars and fixed (2026-12-21,
  [boh-model.md](../formats/boh-model.md#lights)); to be seen on the consoles.

The crash after the first career race (2026-11-30) is gone: career races
play on the console (checked 2026-12-04). Which change fixed it is not
confirmed (a render target now waits for the GPU before it is freed).

Still open: after a shader change, the car screen's
first draw compiles six programs (~2.7 s; the cache is keyed by the
shaders' source, so a run without changes loads them); the THQ movie decodes
slower than it plays (decode on a worker thread); the scene's own work in a
race (~30 ms a frame outside the device).

## Testing on the console

- The frame and menu statistics are log diagnostics: a developer build
  logs them when `ux0:data/Engstrom/dev.toml` holds `[log]` /
  `diagnostics = true` ([building.md](building.md), "The log").
- With the Vita's memory card mounted over USB (VitaShell), an installed
  title is updated by copying `build/vita/src/apps/<app>/<app>.self` to
  `ux0:app/<TITLE ID>/eboot.bin`.
- `ux0:data/vkvita/config.txt` sets vkvita's logging
  (`debug = info, unsupported, profile`, `compat = shader_cache`,
  `log_path = ux0:data/vkvita/log.txt`). Leave `shaders` off unless a
  shader fails to compile: writing every shader's source to the log makes
  each first draw take seconds.
- `profile` logs, every `profile_interval` frames, the frame time, the time
  spent waiting for the GPU, draws and passes.
- Crash dumps land in `ux0:data/` as `.psp2dmp`; xyzz's vita-parse-core
  reads them against the program's ELF (`build/vita/src/apps/<app>/<app>`).
