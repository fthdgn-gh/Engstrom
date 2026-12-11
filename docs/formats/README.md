# Game files

Where everything lives in a Juiced install, and what we know about each file
type. Counts are entries inside the `.dat` archives (see
[dat-archive.md](dat-archive.md)), named with the community path list; about
6% of entries have no known name and are counted as `?`.

**Status** says how far each format is understood: *documented* (has its own
page), *identified* (purpose known from code or content, layout not yet
written up), or *unknown*.

How the game starts, where it keeps its settings, its command-line switches
and its hidden split-screen mode: [startup.md](startup.md),
[split-screen.md](split-screen.md). The LAN game's protocol: [network.md](network.md); the online services: [online.md](online.md). The player's
profiles (`juicey.dat`) and the arcade progress in them:
[saves.md](saves.md). The career mode's rules and data:
[career.md](career.md). What a force-feedback wheel and a pad feel:
[force-feedback.md](force-feedback.md).

## Containers

| Path | What | Status |
|---|---|---|
| `*.dat` (top level), `cars/*.dat`, `tracks/**/*.dat` | Archives | documented: [dat-archive.md](dat-archive.md) |
| `audio/**/<bank>.dat`, `<bank>.dsb`, `<bank>.cfg` | Audio banks | documented: [audio-banks.md](audio-banks.md) |
| `movies/*.bik` | Bink 1 video | external format (FFmpeg decodes it) |
| `attracts/*.hdr`, `attracts/*.dat` | Attract-mode replays (replay files) | documented: [replays.md](replays.md) |
| `replay.dat`, `steering.dat`, `gp.info` | Small loose files | unknown |

## Inside the archives

| Extension | Found in | Count | What | Status |
|---|---|---|---|---|
| `.pmd` | `mesh.dat`, `carmesh.dat`, `cars/*.dat` | 10,034 | Material definitions (text) | documented: [materials.md](materials.md) |
| `.ddt` | `textures.dat`, `cartextures.dat`, `ui.dat`, `cars/*.dat` | 4,127 | Textures (DXT1/DXT5/ARGB with mips) | documented: [ddt-texture.md](ddt-texture.md) |
| `.dds` | `effects.dat`, `textures.dat` | 21 | DirectDraw Surface textures: noise and function maps for effects, menu environment cube maps (DXT1, DXT3, DXT4, 32-bit) | external format; reader `src/assets/dds_texture.*` |
| `.d8m` | `mesh.dat`, `carmesh.dat`, `cars/*.dat` | 8,167 | Meshes: groups per material, LODs, Direct3D vertex declarations | documented: [d8m-mesh.md](d8m-mesh.md) |
| `.d8m` | `tracks/*.dat` | 108 | Route material tables (not meshes) | documented: [track.md](track.md) |
| `.boh` | `models.dat`, `carmodels.dat`, `cars/*.dat` | 428 | Model hierarchies: nodes, transforms, part attachment points, light flares | documented: [boh-model.md](boh-model.md) |
| `.ocd`, `.ocl` | `mesh.dat`, `cars/*.dat`, `tracks` | 258 | Possibly collision data | unknown |
| `.fxo` | `effects.dat` | 74 | Compiled Direct3D 9 effects (shader model 1.1) | documented: [effects.md](effects.md), [material-programs.md](material-programs.md) |
| `.cam` | `scripts.dat` | 107 | Track intro cameras (`<route>_intro.cam`); the race cameras are in code | identified: [cameras.md](cameras.md) (the chase camera) |
| `.txt` | `scripts.dat`, `effects.dat` | 189 | Game data tables as text: cars and paints, parts, handling, career, input | partly: [car-defs.md](car-defs.md), [controls.md](controls.md), [car-dynamics.md](car-dynamics.md) (`dynamic_*.txt`), [game-modes.md](game-modes.md) (`arcaderaces.txt`), [opponents.md](opponents.md) (`cmscrews.txt` drivers), [career.md](career.md) (`cms*.txt`) |
| `.d8f` | `ui.dat` | 130 | Probably fonts | unknown |
| `.ui` | `ui.dat` | 208 | UI window layouts (text) | documented: [ui-windows.md](ui-windows.md) |
| `.eng`, `.fre`, `.ger`, `.ita`, `.spa` | `ui.dat` | 1,080 | Window captions, UTF-16LE, one per line | documented: [ui-windows.md](ui-windows.md) |
| `.atm` | `tracks`, `ui.dat` | 109 | Atmosphere: sky colours, fog, ambient, three lights (text, `[BeginAtmosphere]`) | documented: [track.md](track.md#atm-atmosphere) |
| `.tdf`, `.d8w` | `tracks` | 117 | Track definitions; route texture directories | documented: [track.md](track.md) (rest of `.d8w` open) |
| `.cld`, `.shd`, `.spl`, `.pqh`, `.sqh` | `tracks` | 380 | Track data (collision, splines, shadows, ...) | unknown; see [track.md](track.md#open) |

Loose files under `tracks/` (outside archives): `.d8g` geometry layers and
the `.d8t` texture pool, `_shadowMaps.txb` and the `.dlh` node hierarchies
(sky, flares, dynamic objects; two node kinds still open) are documented in
[track.md](track.md).

## Leftovers in the archives

`scripts.dat` still contains a few development files (`.bak`, `.bkup`,
`.old`, a `.bat`, a SourceSafe `.scc`) and numbered copies (`.000`–`.012`).
They are not needed by the game but can be useful when reverse engineering a
format.
