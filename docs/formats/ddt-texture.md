# Textures (`.ddt`)

Every texture the game uses: 4,127 files in `textures.dat`,
`cartextures.dat`, `ui.dat` (`textures\`) and `cars/*.dat`. The game requests
a texture by name from its texture library, which opens `<name>.ddt`.

Reader and PNG converter: `tools/ddt.py`. **Status:** layout confirmed
by decoding DXT1, DXT5 and A8R8G8B8 textures to correct-looking images.
**Open:** the parsing code in the game has not been located yet (texture
data reaches it through the file system's stream interface), so the sampler
field meanings below come from their values, not from code.

## Layout

A 44-byte header, then the mip levels from largest to smallest, then padding.

| Offset | Type | Name | Meaning |
|---|---|---|---|
| 0 | 4 bytes | `format` | `DXT1`, `DXT5` (FourCC), or a Direct3D 9 format number as uint32 (21 = `A8R8G8B8`) |
| 4 | uint32 | `width` | |
| 8 | uint32 | `height` | |
| 12 | uint32 | `mipCount` | Number of mip levels (e.g. 9 for 256×256) |
| 16 | uint32 | `minFilter` | Direct3D `D3DTEXTUREFILTERTYPE`: 1 point, 2 linear (from values) |
| 20 | uint32 | `magFilter` | same |
| 24 | uint32 | `mipFilter` | same |
| 28 | uint32 | `addressU` | Direct3D `D3DTEXTUREADDRESS`: 1 wrap, 3 clamp (from values) |
| 32 | uint32 | `addressV` | same |
| 36 | float | `lodBias` | Mip LOD bias; almost always −1.5 |
| 40 | uint32 | `unknown` | 0 in PC textures |
| 44 | — | levels | Level *i* is `max(1, width >> i)` × `max(1, height >> i)` |

Level sizes: DXT1 = 8 bytes per 4×4 block, DXT5 = 16 bytes per 4×4 block
(at least one block per level), A8R8G8B8 = 4 bytes per pixel stored as
B, G, R, A.

After the last level the data is padded so that everything after the header
is a multiple of 256 bytes. The padding is usually zeros; in some files it
contains leftover bytes from the export tool, which should be ignored.

**Exceptions:** 9 large textures (e.g. `island.ddt`, `cityleft.ddt`,
`fence_oval.ddt`) store only the top level although `mipCount` is 9 or 10.
Readers should take levels while data remains.

## Formats seen

| Format | Files |
|---|---|
| A8R8G8B8 (21) | 3,262 |
| DXT5 | 517 |
| DXT1 | 339 |
| `0x13` (19) | 6, all named `ps2_*_env.ddt`, header fields differ; presumably PlayStation 2 leftovers, not used on PC |
| X8R8G8B8 (22) | 2 (e.g. `numberplate.ddt` in `cars/focus_2.dat`) |
| `0x01` | 1 (`bluetest.ddt`, a test file) |

## Sampler settings seen

| min / mag / mip filter | address U / V | Files |
|---|---|---|
| 2 / 2 / 1 | 1 / 1 | 1,670 |
| 2 / 2 / 2 | 1 / 1 | 1,032 |
| 2 / 2 / 1 | 3 / 3 | 743 |
| 1 / 1 / 1 | 1 / 1 | 623 (mostly UI) |
| 2 / 2 / 2 | 3 / 3 | 48 |
| 7 / 1 / 1 | 1 / 0 | 6 (the `ps2_*_env` files) |
