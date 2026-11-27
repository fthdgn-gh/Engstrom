# Start-up, settings and hidden modes

What the game does when it starts, where it keeps its settings, the
switches it accepts and the modes it hides. The port reads the same
settings and files.

## Settings

The game reads its settings from the registry key
`HKEY_CURRENT_USER\Software\THQ\Juiced`, written by `JuicedConfig.exe`:

| Value | Meaning |
|---|---|
| `Adapter` | Display adapter |
| `RezHeight`, `RezDepth` | Resolution height and colour depth |
| `Windowed` | Windowed mode |
| `widescreen` | Widescreen |
| `Shaders` | Shader quality |
| `Antialiasing` | Antialiasing |
| `threading` | Threaded rendering |
| `language` | Language index |
| `audioflags` | Audio options |
| `MultiTurn` | Steering option |
| `RezWidth` | Resolution width |
| `apppath` | The install folder |

The key also holds the copy protection's message texts (`NO_DISC`,
`WRONG_DISC`, ...), and the installer's uninstall entry (display name
`JuicedTheGame`) has the install folder again as `InstallLocation`. Both
paths stay as installed when the game folder is moved.

The port reads, never writes: `apppath` and `InstallLocation` to find the
game when it is not given (each checked for `scripts.dat`), `language` for
its first language, and on its first run `RezWidth`, `RezHeight`,
`Windowed` and `widescreen` for its window (`[display]` in
`settings.toml`: size, full screen at the desktop's own resolution, the
16:9 lenses; `--window` gives a window of that size instead). The
Direct3D 9 values (`Adapter`, `RezDepth`, `Shaders`, `Antialiasing`,
`threading`) do not apply to it; `audioflags` and `MultiTurn` are not
decoded.

If the settings can't be read, the game starts a helper (**Open:**
presumably `JuicedConfig.exe`) or shows an error.

### reg.cf1 (the GRAPHICS page)

`%APPDATA%\THQ\Juiced\reg.cf1`, 0x4c bytes, little-endian dwords: 0x10000;
a checksum (the 32-bit sum of the next seven); SHADOWS (1 no, 2 yes);
REFLECTIONS (0..3: off, low, medium, high); TRACK DETAIL (float 0..1);
MOTION BLUR, LIGHT FLARES (the glow), DEPTH OF FIELD (0/1); BRIGHTNESS
(float, 0.5 the default); nine zeros; a leftover stack address. Read at
start; rewritten whenever the game's save job writes a file, not when the
page closes. The rest of the options live in the profile (`juicey.dat`; the
first twenty option values appear at offset 0xc17a in one save; the layout
of the rest is open). The port reads reg.cf1 once, the first time, into its
own settings file (`game::applyGameGraphics`).

## Languages

Eight, the last three added by Patch #1: English, French, German,
Italian, Spanish, Czech, Polish, Russian, by letter `e f g i s c p r`
(the game's table "efgiscpr"). Each has its string table in `scripts.dat`
(`english.txt`, `french.txt`, ...), its windows' captions in `ui.dat`
(`windows\<language>\<window>.<eng|fre|ger|ita|spa|czk|pol|rus>`), its
controls file (`controls_dx9_<letter>.txt`, the CONTROLS page's names),
its controller prompts (`ui_selecta_<letter>`...) and its speech banks
(`audio/speech/race<letter>`, `ui<letter>`). An English install has the
five original languages complete; patch 1.1 adds `czech.txt` and
`polish.txt` (568 of Czech's lines empty), and no captions, controls or
speech for the new three; nothing for Russian. The game picks the language
from JuicedConfig's `language` value, which is 9 for English (Windows'
primary language id). **Open:** the other languages' values; the port
takes them to be their Windows ids too (not seen). The default UNITS are
MPH in English, KPH in the others.

The English install's fonts (`.d8f`) lack some Czech and Polish letters:
drawn by the port, Č, Š and Ę come out as boxes, while Á, Í, Ä, Ü and Ñ
draw. **Open:** which letters the fonts have exactly, and how a Czech,
Polish or Russian install draws its text (fonts of its own?).

The port: `config/languages.toml` lists them; `assets::setLanguage` once
at start-up (the settings' `language`, else the game's own value, else
English); every text, caption, controls file and prompt then comes in that
language, English's where the install lacks it (whole files, and single
empty lines of a string table). The viewer takes `--language`. The GAME
page has a LANGUAGE row (Engstrom's; the game sets its language outside
the game) where the VIBRATION row is, which PC never shows; it offers the
languages the install has text for, and DONE puts the whole front end in
the new one at once (OPTIONS opens again in it). The controls files are
Latin-1 and are read as such.

## Start-up order

1. Read the settings (above).
2. Mount the game folder as the root file system.
3. Open `game.dat` if it exists. It isn't shipped; without it the game
   reads from the folder.
4. Create the shared material and texture caches, keyed by name (see
   [materials.md](materials.md)).
5. Open `textures.dat`.
6. Open the `startup` window (`windows\startup.ui` in `ui.dat`, see
   [ui-windows.md](ui-windows.md)).
7. Open `scripts.dat`.
8. Load `controls_dx9_<e|f|g|i|s>.txt`, picked by the language (English,
   French, German, Italian, Spanish; Patch #1 adds `c`, `p`, `r` for Czech,
   Polish and Russian).

## Command-line switches

Compared without regard to case.

| Switch | Effect |
|---|---|
| `-1` … `-7` | Sets an option to 2, 4, 6, 8, 32, 64 or 100 (**Open:** meaning) |
| `-localfx` | Local effects |
| `-debugfx` | Local and debug effects |
| `-nonpured3d` | No pure Direct3D device |
| `-mtd3d` | Multithreaded Direct3D device |
| `-r` | Removes the 60 fps frame limiter |
| `-rf`, `-x`, `-s`, `-n` | Flags (**Open:** meaning) |
| `-i` | Skips the disclaimer; the first screen is `loading` |
| `-wet` | **Open:** presumably wet weather |
| `-m` | Clears a setting `-i` applies (**Open:** meaning) |
| `-cruise` | Checked, but has no effect |
| `-automod <n>` | Auto-mod with a number |
| `-host` | Host a network game |
| `-connect <addr>` | Join a network game |
| `-name <s>`, `-email <s>`, `-ppass <s>` | GameSpy profile |

## System checks

The original refuses to start when Windows reports less virtual address
space than physical memory. That is true on any PC with more RAM than a
32-bit process can address: the "requires Virtual Memory" error. Patch #1
removed the check, and the port has none. The game also refuses to run
while an installer (`setup.exe`) window is open, and brings an existing
game window forward instead of starting twice.

## Hidden split-screen mode

The console versions' two-player split screen is still in the PC game,
unreachable from its menus:

- `multi.ui` ("SPLITSCREEN: play a splitscreen game on one console",
  "SYSTEM LINK PLAY"): choosing split screen sets the game mode to 3 and
  the player count to 2, then opens the quick-race setup (`instant_manu`).
- Downstream: a two-player car select (`split_selcar.ui`: `CAR3D2`,
  `CARNAME2`, `READY2`, `PLAYER2LOGO`), the quick race routing mode 3 to it
  and back to `multi`, and a split-screen race HUD (`hud_split.ui`). All
  are translated into the five languages.
- The PC options screen still lists "VIBRATION (PLAYER 2)" and
  "AUTO-GEARS (PLAYER 2)".
- On PC the main menu's multiplayer entry sets mode 1 and goes straight to
  `link_search` (LAN games), so the `multi` menu never opens. The
  `controls_dx9_*.txt` files define only `DRIVER1`, so a second player has
  no bindings (`controls_xbox.txt`'s `DRIVER2`/`DRIVER3` are alternative
  pad layouts, not a second player).

**Open:** whether the race renderer still draws two viewports on PC. The
port's input layer reads devices per player so the mode can be revived.
