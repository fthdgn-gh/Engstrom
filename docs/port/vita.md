# The PS Vita (homebrew)

Engstrom's PS Vita build is in progress: the graphics backend runs on the
console (`gfxcheck`, at 60 fps), the game itself is not built for it yet.
It is homebrew for a Vita with HENkaku/Ensō, made with the open VitaSDK;
Sony's own SDK is for licensed studios, which a GPL project cannot use.

## How it is built

On Linux or WSL with VitaSDK installed (`~/vitasdk`, or `VITASDK` set):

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
that it comes from the cache in a few milliseconds.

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

## Testing on the console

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
