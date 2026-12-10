# .dat archives

Used by every top-level `.dat` (`textures.dat`, `ui.dat`, `scripts.dat`,
`mesh.dat`, ...), `cars/*.dat`, `tracks/**/*.dat` and `attracts/*.dat`.
Audio banks under `audio/` use a different format (see
[audio-banks.md](audio-banks.md)). `replay.dat` and `steering.dat` are not
archives.

Reader: `tools/dat.py`. **Status:** all 132 archives (27,161 entries)
read and decompress; output matches jTommy's `JuicedUnDAT` byte for byte.

All values are little-endian.

## Header (offset 0)

| Offset | Type | Name | Meaning |
|---|---|---|---|
| 0 | int32 | `entryCount` | Number of entries |
| 4 | uint32 | `tableOffset` | File offset of the entry table (usually near the end) |

## Entry table (at `tableOffset`, `entryCount` × 20 bytes)

| Offset | Type | Name | Meaning |
|---|---|---|---|
| 0 | uint32 | `nameHash` | Hash of the lower-case path (below) |
| 4 | uint32 | `offset` | File offset of the data or the chunk list |
| 8 | int32 | `chunkCount` | Number of compressed chunks |
| 12 | int32 | `packedSize` | Total compressed size; 0 = stored uncompressed |
| 16 | int32 | `size` | Uncompressed size |

## Entry data

- `packedSize == 0`: `size` raw bytes at `offset`.
- Otherwise `offset` points to `chunkCount` chunk records:

  | Offset | Type | Meaning |
  |---|---|---|
  | 0 | uint32 | File offset of the chunk |
  | 4 | int32 | Compressed size of the chunk |

  Each chunk is a zlib stream (`78 9C`) that inflates to at most 0x8000 bytes.
  Concatenating them gives `size` bytes.

## Names

Names are not stored; entries are keyed by a hash of the lower-case path
(Latin-1 bytes `s`, length `n`):

```
hash = 0
for i in 0 .. n-2:
    for j in i .. n-1:
        hash += (s[i] + i) * (s[i] + 7) * (s[j] + 19) * (s[j] + j)   # 32-bit wrap
return hash % 0xEE6B2800
```

A list of known paths (`FileNames.list`, from
[Ekey/JCED.DAT.Tool](https://github.com/Ekey/JCED.DAT.Tool)) resolves 25,573
of the 27,161 entries.

## Folders and loose files

The game opens each archive as a folder of its name: `scripts` is
`scripts.dat` when that file is there and reads as an archive, else the
plain folder `scripts/` (the same for `cars/350z`, `tracks/...`). A file
the archive does not hold is then looked for loose, as
`<archive name without .dat>/<path>`; a file the archive holds is always
the archive's. Asking whether a file exists (its size) looks only inside
the archive.

So an install unpacked by the modding tools (Ekey's J1 Unpack; the `.dat`
files renamed away, such as `_scripts.dat`) runs from the folders, and a
packed install can take extra files beside an archive. Engstrom reads both
the same way (`core::GameFiles::mount`).
