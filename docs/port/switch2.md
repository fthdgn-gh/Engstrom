# The Switch 2 (homebrew)

Engstrom runs on a Switch 2 as a homebrew program: an NRO started from
hbmenu on a console running kaiHEN. Nintendo's own SDK is for licensed
studios under an NDA, which a GPL project cannot use; this build uses
ouncebrew's open SDK instead, and nothing in this repository is an exploit
or needs one beyond the console being opened already.

## How it is built

On Linux or WSL with devkitPro's devkitA64 and switch-dev (`DEVKITPRO`, by
default `/opt/devkitpro`), from the exact revisions in
`tools/switch2/pins.sh`:

1. `tools/switch2/build_deps.sh`:
   - ouncebrew's SDK packages, checked against their SHA-256 and installed
     into devkitPro with `dkp-pacman`: **libounce**, the system library (the
     Switch 2's libnx, with its CMake toolchain `libounce/cmake/Switch2.cmake`),
     and **OunceVK**, Mesa's NVK with a Switch 2 backend (Vulkan 1.4), linked
     into the program;
   - **SDL3**: nx-mod/sdl3-nx, with `tools/switch2/patches/sdl3-nx-switch2.patch`
     (OunceVK's Vulkan in place of the Switch's deko3d; SDL's CPU and memory
     queries through the kernel, not `sysctl`, which belongs to the network
     service and hangs a program that has not started it; the pads named as
     a Pro Controller, so prompts and buttons follow Nintendo's layout; a
     lone Joy-Con's stick read as an analogue stick, turned for the
     sideways hold; no controller screen opened by SDL itself: see
     "Controllers"),
     into `$ENGSTROM_SWITCH2_DEPS/prefix` (default `~/engstrom-switch2-deps`).
2. `tools/switch2/build_ffmpeg.sh`: FFmpeg (movies, music) for the
   Switch 2's CPU, into `build/deps/ffmpeg-switch2`.
3. `tools/switch2/build.sh`: Engstrom with libounce's toolchain
   (`cmake/switch2/switch2.cmake`), packed as
   `build/switch2/src/apps/engstrom/engstrom.nro`: the program (static: it
   loads no shared libraries), its name, author and version (the NACP), its
   icon (`cmake/switch2/icon.jpg`, made by `tools/make_branding.py`) and
   `config/` and `data/` in its romfs.

The graphics are SDL_gpu's Vulkan backend on OunceVK, with the same SPIR-V
shaders as Linux and Windows. On GitHub the `switch2` job of
`.github/workflows/build.yml` builds it in devkitPro's devkitA64 image; its
artifact is `engstrom-<version>-switch2`, attached to a release under the
same name (building.md, "Releases").

## Installing and the folders

- **Engstrom**: the release zip is laid out as the SD card: unpacked at the
  card's root, `engstrom.nro` lands in `switch/engstrom/`, where hbmenu
  lists it. An update replaces the NRO.
- **The game's files** (the user's Juiced install) and **Engstrom's own**
  (settings, controls, profile copies, `engstrom.log`): both in
  `sdmc:/switch/engstrom/`, beside the NRO; their names never clash. The
  game folder is searched for as on a desktop, then in
  `sdmc:/switch/engstrom` and `sdmc:/engstrom` (building.md, "Where
  Engstrom keeps its files").
- **The PC game's saves**, to bring its profiles over: its `SAVE` folder
  copied as `sdmc:/switch/engstrom/game-saves/` (read, never written).

## The console's specifics

- First run: full screen, widescreen (`config/defaults/switch2.toml`); the
  graphics keep Engstrom's defaults, the GPU being a desktop-class one.
- The main menu keeps QUIT (only "ARE YOU SURE?"): leaving returns to
  hbmenu, steadier than leaving through HOME (the Vita and PS5 keep it
  too; `config/frontend.toml`).
- **Controls**: the NINTENDO SWITCH preset (`config/controls-switch.toml`)
  on a first run: ZR gas, ZL brake, B nitro, A handbrake, Y reverse, X
  change view, R / L gears. The Switch's ports of other consoles' racing
  games keep the buttons' places (ZR / ZL pedals in Burnout Paradise
  Remastered and GRID Autosport, B boost in Burnout Paradise), so it is the
  PS5's PLAYSTATION preset place for place. Mario Kart's A to accelerate
  was not followed: Juiced's pedals and nitro want the triggers and the
  thumb free, as in those games.
- The program gets about 6.8 GiB and six CPU cores.
- **LAN**: the console takes packets for 255.255.255.255 without an error,
  but they never reach the network (measured 2026-12-28), so broadcasts go
  to the network's own broadcast address, worked out from the console's
  address and mask (`net::broadcastAddress`). Its Wi-Fi also sleeps when
  nothing is sent, and hears almost no broadcast then (1 search in 25; all
  with a packet every 0.2 s): a host sends the router a byte every 0.15 s
  (`net::stayAwakeAddress`, `LanTransport::Hooks::stayAwakeBy`), or nobody
  would find its game.
- **Threads** cannot be detached (`std::thread::detach` throws): keep them
  and join them.

## Controllers

SDL (sdl3-nx) always lists eight pads, one per player slot; Engstrom takes
those with a controller attached (`src/platform/sdl3/switch_controllers.cpp`;
slot 1 is also the Joy-Cons on the console). What each slot is, and any
change, goes to `engstrom.log` ("switch pads: ...").

- **A pair of Joy-Cons** (on the console, or off it as one controller) is
  one player's pad: the NINTENDO SWITCH preset.
- **A lone Joy-Con held sideways** (one player each in split screen): the
  SDL port gives its four buttons the face buttons' places as seen
  sideways, SL and SR as ZL and ZR, its stick as the left stick (turned
  with the hold: up on the stick is left on a left Joy-Con, right on a
  right one), its click as the left stick's click, its own + or - as START.
  It drives with a layout of its own whatever the preset
  (`config/controls-switch-joycon.toml`, `play::applySidewaysLayout`):

  | Control | Action |
  |---|---|
  | Stick | steer |
  | SR / SL | gas / brake (held at a standstill: reverse) |
  | bottom / right button | nitro / handbrake |
  | top / left button | gear up / down (a Sprint's gears are manual) |
  | stick click | horn |
  | + or - | a tap pauses; held a second, RESET CAR |

  No CHANGE VIEW, look back, glance or crew orders: no button is left for
  them that a thumb on the stick would not catch.
- **Split screen**: with one pair of Joy-Cons off the console and nothing
  else, SPLITSCREEN is offered; choosing it shows the system's controller
  screen for two players (hold a Joy-Con sideways, press SL + SR). If that
  screen cannot be shown (not run as an application), the pair is split
  in two by Engstrom itself, the right Joy-Con player 2's; backing out of
  the screen leaves MULTIPLAY as it was. BACK out of
  MULTIPLAY, and quitting, join the two Joy-Cons into one controller again.
  Player 2 then joins on the car screen with their Joy-Con's + or -.

## Licences

libounce (ISC and MIT), OunceVK (Mesa: MIT) and sdl3-nx (zlib) allow
linking into a GPL program. kaiHEN's own library (GPL-2.0-only, which
GPL-3.0 code cannot be combined with) is not linked.

## Open

- **Open:** speed and memory in a full race, measured on the console.
- **Open (not yet run on the console):** the lone Joy-Con's stick turn and
  buttons, SL / SR as the pedals, the controller screen from hbmenu (or the
  split without it), the join afterwards, a Joy-Con 2's style as the
  system reports it, and whether SDL reports a keyboard (which would offer
  SPLITSCREEN with one pad).
