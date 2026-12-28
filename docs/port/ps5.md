# The PS5 (homebrew)

Engstrom runs on a PS5 as a homebrew title: a console with a jailbreak and
etaHEN, titles listed by ShadowMountPlus from `/data/homebrew/`. Sony's own
SDK is for licensed studios under an NDA, which a GPL project cannot use;
this build uses the open homebrew tools instead, and nothing in this
repository is an exploit or needs one beyond the console being opened
already.

## How it is built

`tools/ps5/build.sh`, on Linux or WSL (Ubuntu 26.04: LLVM 21 for the
driver), from the exact revisions in `tools/ps5/pins.sh`:

1. the payload SDK (ps5-payload-dev's, with PS5_PayloadSDK's console layer);
2. RADV, Mesa's AMD Vulkan driver, built for the PS5 by PS5_Vulkan: the
   console's GPU through Vulkan 1.4, linked into the title;
3. SDL 3.4 with PS5_DevilutionX's patch (the console's video, audio and pad
   drivers) and SDL_gpu switched on, its Vulkan backend on RADV. SDL_gpu
   refuses a driver without Vulkan conformance, which this RADV has not
   been through: `tools/ps5/patch_sdl_conformance.py` compiles that one
   check out for the PS5;
4. FFmpeg with the SDK's compiler (`tools/build_ffmpeg.sh`; movies, music);
5. Engstrom with the SDK's CMake toolchain (`cmake/ps5/ps5.cmake`), linked
   into the console's executable format by `cmake/ps5/link-title.sh`
   (adapted from PS5_DevilutionX's, MIT).

The first run builds 1 to 4 into `$ENGSTROM_PS5_DEPS` (default
`~/engstrom-ps5-deps`) and reuses them after. The packages it needs (it
prints the line when one is missing):

```sh
sudo apt install clang lld llvm llvm-dev libclang-dev libclang-cpp21-dev libclang-rt-21-dev libclc-21 \
  libclc-21-dev libllvmspirvlib-21-dev llvm-spirv-21 spirv-tools spirv-tools-dev meson bison flex \
  python3-mako glslang-tools unzip zstd nasm bsdextrautils
```

The title: `build/ps5-release/dist/PPSA98371/` and the same zipped,
`build/ps5-release/dist/PPSA98371.zip`. On GitHub the `ps5` job of
`.github/workflows/build.yml` makes it in an Ubuntu 26.04 container and
keeps the dependencies (about 1 GiB) until the pins change; its artifact is
`engstrom-<version>-ps5`, attached to a release as `PPSA98371.zip`
(building.md, "Releases").

## Installing and the folders

- **Engstrom**: the title folder, copied (FTP) to
  `/data/homebrew/PPSA98371/`: the program (`eboot.bin`), `config/`,
  `data/`, `sce_sys/` (its name, tile and backgrounds), `sce_module/libc.prx`, the
  licences, `BUILD-INFO.txt`. An update replaces the folder.
- **The game's files** (the user's Juiced install) and **Engstrom's own**
  (settings, controls, profile copies, `engstrom.log`): both in
  `/data/engstrom/`, which an update leaves alone. Their names never clash.
  The game folder is searched for as on a desktop, then in `/data/engstrom`
  and `/mnt/usb0/engstrom`, `/mnt/usb1/engstrom` (building.md, "Where
  Engstrom keeps its files").
- **The PC game's saves**, to bring its profiles over: its `SAVE` folder
  copied as `/data/engstrom/game-saves/` (read, never written).

## The package

`tools/ps5/make_pkg.sh` (after `build.sh`, on Linux or WSL) makes the same
title folder into a debug package, `build/ps5-release/pkg/engstrom-ps5.pkg`,
for the console's package installer (etaHEN's, or any that hands a `.pkg`
to the system). The package is made by Alembic's command-line tool
(fthdgn-gh/Alembic, GPL-3.0), built from its repository at a pinned
revision on the first run. The key files a debug package is made with are
never in this repository: the script fetches them at pinned commits of the
projects that publish them and checks each by its SHA-256, as Alembic's own
CI does: ProsperoPkgTool's public key moduli, LibOrbisPkg's `Keys.cs` (the
debug licence; without one the title shows a lock) and LibProsperoPKG's
`Keys.cs` (the keystone, which a homebrew title has none of). Alembic also
makes `sce_sys/icon0.dds` from `icon0.png`. `eboot.bin` and `libc.prx` are
fake-signed already and go in unchanged. The outer seed is taken from
`eboot.bin`'s digest, so a build packs to the same bytes each time. CI
makes it in the `ps5` job (its `-ps5-pkg` artifact); releases carry it
unzipped, as `engstrom-<version>-ps5.pkg` (from 0.2.2).

Installed, the title lives where the system keeps installed games (its own
files read-only, as in a folder title). The folder title and the package
have the same title ID: use one or the other.

An installed package runs in the console's app sandbox, whose root is
remapped, so `/data` (and so `/data/engstrom/`) is not visible to it — the
folder title sees `/data` only because ShadowMountPlus grafts it in. See
"Reading the game files" for how the package reaches its files without
depending on ShadowMountPlus.

## Reading the game files

The game files and Engstrom's own files are in `/data/engstrom` (the one
path `kPs5DataDir` in `platform_sdl3.cpp`). A packaged title cannot see
`/data` from inside its sandbox, and we do not want to depend on
ShadowMountPlus. Instead a small **loader helper** (`tools/ps5/graft/`)
grafts the real `/data/engstrom` into the game's sandbox — scoped to that one
folder, not the whole filesystem — with no mount daemon and no game files
bundled in the package.

The helper (`engstrom-graft.elf`) is built in step 4c of `tools/ps5/build.sh`
and its bytes are **compiled into the eboot** (`tools/ps5/embed_payload.py`
writes `graft_payload_ps5.h`, `kGraftPayload`). It is not shipped as a file:
a packaged title cannot read an ELF back out of `/app0` intact, because
Alembic fake-signs executables and compresses the package's PFS, so a
`read()` there returns a reprocessed, short file. At startup, before it reads
its game files, Engstrom hands the embedded helper to the console's ELF loader
itself (`pushGraftPayload` in `main.cpp`): it streams the raw ELF over a TCP
connection to `127.0.0.1:9021` and closes, the way `prospero-deploy` does, and
the loader runs it. So there is no manual step; the one requirement is a
jailbroken console with the ELF loader listening. (`tools/ps5/graft.sh`
`<host>` can still push a standalone build by hand for a test.)

The helper swaps its own sandbox root for the kernel root (the
`ps5-payload-sdk` `list_files` pattern), then looks in `/mnt/sandbox` for the
title's sandbox dir (`PPSA98371_<n>`) and nullfs-binds `/data/engstrom` onto
the same path inside it. After that Engstrom's own `open("/data/engstrom/...")`
resolves there. It writes `/data/engstrom/graft-result.txt` as a record.

Two wrinkles the helper handles, both found on the console (2026-12-11):
a launch makes a protected base sandbox `PPSA98371_000` that refuses the
mount (`EPERM`) as well as the writable `PPSA98371_001` the game runs in, so
the helper skips any sandbox that already has the files and grafts the one
that does not; and a crashed run leaves a stale sandbox behind, so it keeps
polling to catch the live one. The game also retries the folder search for
up to 15 s before the "files not found" screen
(`resolveGameFolderOnPlatform` in `main.cpp`), covering the gap between the
push and the graft landing. A graft can land later than that (seen on the
console, 2026-12-11): the "files not found" screen then asks about once a
second whether the files are in place (`ErrorScreenOptions::recheck`) and,
once they are, ends with `Recovered`, and Engstrom starts again and finds
them. The log lives in the grafted folder too, so it cannot open before the
graft: the lines so far are kept and written when it opens, right after the
search finds the files. Proven end to end on firmware 12.60 with kstuff
(2026-12-11): installing the package and launching it is all it takes — the
game self-pushes the helper, the loader grafts `/data/engstrom`, and read and
write both work through the mount. A folder install with ShadowMountPlus finds
its files first and never pushes.

## The console's specifics

- **First-run options**: `config/defaults/ps5.toml`, every graphics option
  at its highest and the full screen.
- **The screen**: the game renders at the console's output (3840 x 2160 on
  a 4K screen); text there is the game's for 1920 x 1080 at twice its
  size (frontend.md, "Wide screens").
- **The splash**: while a title starts the shell shows its `sce_sys/pic1.dds`
  over the title's frames until the title dismisses it
  (`sceSystemServiceHideSplashScreen`, called once the window is made). A
  title without one shows none; a missed call leaves the splash up over a
  game that runs, sound and all.
- **Controls**: the PLAYSTATION preset (`config/controls-playstation.toml`)
  on a first run: R2 / L2 throttle and brake, the face buttons as the PS
  Vita's.
- **The log**: `/data/engstrom/engstrom.log`, started afresh each run and
  never past 1 MiB; for a package, opened once the graft lands (above). A
  release build logs errors only; for a full log, a
  build with `ENGSTROM_PS5_BUILD=build/ps5-logs
  ENGSTROM_PS5_CMAKE_ARGS=-DENGSTROM_LOGS=ON tools/ps5/build.sh` (and a
  `/data/engstrom/dev.toml` with `[log] diagnostics = true` for every
  note). The console's kernel log (klogsrv, port 3232) shows the title's
  launch, its end and the shell's view of it.
- **Memory**: the title asks for 1 GiB of flexible memory
  (`kernel.flexibleMemorySize` in `cmake/ps5/sce_sys/param.json`); the
  console refused a title asking for 2 GiB. Loading keeps the GPU uploads in
  flight bounded (64 MiB), which the console needed. Large memory beyond
  that would come from direct memory, not done yet.
- **The program's folder** comes from SDL (`/app0/`): a title is started
  without an `argv[0]`.
- **Names on the internet** (GET MODS, online play): the SDK's `getaddrinfo`
  found none, as it never starts the network. Engstrom starts it
  (`sceNetInit`) and asks the console's resolver itself (`net::lookUpIpv4`);
  works on the console (2026-12-28).
- **LAN races**: the console refuses a title the ports it asks for by number
  (`bind`: EACCES, errno 13; `sceNetBind` the same). Measured in the package
  on 2026-12-28 (firmware 12.60): UDP 8666, 8667, 9308 and 50666 and TCP 8666
  refused; UDP 3658 and a port the console picks (0) allowed. So a PS5 uses
  those two ([formats/network.md](../formats/network.md), "Search").
  Raced against a PC the same day, the PS5 hosting and joining.

## Open

- **A crash** (2026-11-28, reported at the end of the session; not looked
  into yet). The first CI run of the `ps5` job also failed in its build
  step.
- In EXTRAS on the console, the selection bar jumps back to the first row
  at the fifth item (not seen on a desktop at any size, keyboard or pad).
- Shader compiles on the console at first use may stutter.
