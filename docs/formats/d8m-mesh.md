# Meshes (`.d8m`)

Geometry for cars, car parts, scenery and UI models: 8,167 files in
`mesh.dat`, `carmesh.dat` and `cars/*.dat` (4 of them empty, leaving 8,163
to parse). The 108 `.d8m` files in `tracks/*.dat` are route material tables,
not meshes ([track.md](track.md)).

Reader, OBJ exporter and wireframe preview: `tools/d8m.py`.
**Status:** two layouts understood; 8,157 files (99.9%) parse exactly to the
last byte with both the Python and the C++ reader (`assetcheck`), and
wireframe previews of car parts look correct. **Open:** 6 files in `mesh.dat`
(`garage`, `skyline`, and the GT-R/RX-7 light meshes) use something else.
The game's loader has not been located yet. Track geometry uses a related
format, [`.d8g`](track.md#d8g-geometry-layers).

All values are little-endian. Both layouts use this **bounds** block
(11 floats, 44 bytes):

| Offset | Type | Meaning |
|---|---|---|
| 0 | float ×4 | Bounding sphere centre x, y, z, and 1.0 |
| 16 | float | Bounding sphere radius |
| 20 | float ×3 | Box minimum |
| 32 | float ×3 | Box maximum |

## Groups and materials

A mesh is a list of **groups**, one draw call each. A group's name is the
name of its material: `mats\<name>.pmd` exists for 88% of groups (see
[materials.md](materials.md)). Most of the rest are car body materials
(`CAMARO_BODY`, `ac_nsx_body`, ...), presumably created by the game for
paint jobs. **Open:** confirm.

Most groups are **triangle strips**: draw triangle *i* from indices
*i*, *i*+1, *i*+2, flipping every second triangle's winding, and skip the
degenerate triangles (two equal indices) that join separate strips. Groups
with `primitive` = 1 are plain triangle lists. Confirmed by edge
consistency: read this way, 4,942 of 4,970 checked strip groups and 522 of
529 list groups have every shared edge paired in opposite directions; read
the other way, they do not. Getting this wrong leaves about half the
triangles missing. Front faces are clockwise (Direct3D's default).

Groups with the same name and consecutive `lodMinSq`..`lodMaxSq` ranges are
**levels of detail**. The values are squared distances, e.g. a 350Z spoiler
has `350Z_BODY` at 0–1,000², 1,000–2,000², 2,000–3,000², ...

## Layout A (8,048 files)

```
uint32  indexCount
uint16  indices[indexCount]       // every group's strip or list, in group order
uint32  groupCount
Group   groups[groupCount]
Bounds  bounds                    // whole mesh
```

`Group`:

| Size | Type | Name | Meaning |
|---|---|---|---|
| 36 | char[36] | `name` | Material name, NUL-padded |
| 4 | uint32 | `indexCount` | This group's slice of `indices` (groups take consecutive slices) |
| 4 | uint32 | `primitive` | 0 = triangle strip, 1 = triangle list |
| 44 | Bounds | `bounds` | |
| 4 | float | `lodMinSq` | Squared distance from which this group is drawn |
| 4 | float | `lodMaxSq` | Squared distance up to which it is drawn (`FLT_MAX` = always) |
| 4 | uint32 | `flags` | In car meshes 0, 1 or 3: bit 0, not drawn in the normal pass (all such groups also start past 0 in `lodMinSq`); bit 1, a shadow caster drawn only into the projected shadow's silhouette (the chassis hull and spoilers; [effects.md](effects.md#car-shadow-and-neon)) |
| 4 | uint32 | `elementCount` | Vertex declaration length, including the end marker |
| 8 × n | `D3DVERTEXELEMENT9` | `elements` | Direct3D 9 vertex declaration: stream, offset (uint16), type, method, usage, usage index (bytes); ends with `{0xFF, 0, UNUSED}` |
| 4 | uint32 | `stride` | Bytes per vertex |
| 4 | uint32 | `vertexCount` | |
| stride × count | | `vertices` | This group's own vertex buffer; indices are local to it |

Vertex layouts seen (offsets in bytes):

| Stride | Elements | Groups |
|---|---|---|
| 36 | position (3 float) @0, normal (3 float) @12, colour (D3DCOLOR) @24, UV (2 float) @28 | 19,671 |
| 44 | as above plus a second UV @36 | 16,419 |
| 32 | position @0, normal @12, UV @24 | 1,601 |
| 64 | as 44, plus 20 more bytes (**Open:** not in the declaration) | 585 |
| 24 | position @0, colour @12, UV @16 | 347 |
| 16 | position @0, colour @12 | 69 |
| 20 | position @0, UV @12 | 44 |
| 32 | position @0, colour @12, UV @16, second UV @24 | 22 |

## Layout B (109 files, all in `mesh.dat`)

Older-looking car part meshes. Recognised by the 1.0 at offset 12 (the
sphere's `w`) and an implausible `indexCount` for layout A.

```
Bounds  bounds                    // whole mesh
uint32  vertexCount
Vertex  vertices[vertexCount]     // fixed 36-byte layout A vertex (position, normal, colour, UV)
uint32  indexCount
uint16  indices[indexCount]       // triangle strips
uint32  groupCount
GroupB  groups[groupCount]        // 96 bytes each; all groups share the one vertex buffer
```

`GroupB` is `name[36]`, `indexCount`, a uint32 field, `bounds`, then two
floats. **Open:** the uint32 holds values like 366 or 1036 here, not 0/1;
perhaps a base vertex into the shared buffer. The two floats are not LOD
ranges in this layout (values such as 64.7 and −180.3).
