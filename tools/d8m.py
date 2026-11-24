"""Reader for Juiced .d8m meshes. Format: docs/formats/d8m-mesh.md

  python -I tools/d8m.py info    <file.d8m> [...]
  python -I tools/d8m.py obj     <file.d8m> <out.obj>
  python -I tools/d8m.py preview <file.d8m> <out.png>    (wireframe, three views)
  python -I tools/d8m.py extract <archive.dat> <name> <out.d8m> --names FILE

Pure Python (no dependencies).
"""
import argparse
import math
import os
import struct
import sys

# D3DDECLTYPE -> (struct format, component count)
DECL_TYPES = {0: ("f", 1), 1: ("ff", 2), 2: ("fff", 3), 3: ("ffff", 4), 4: ("BBBB", 4)}
# D3DDECLUSAGE values used by the game
USAGE_NAMES = {0: "position", 3: "normal", 5: "texcoord", 10: "color"}
BOUNDS = struct.Struct("<4f f 3f 3f")  # sphere centre (x, y, z, 1), radius, box min, box max: 44 bytes


class Group:
    """One draw call: a named range of the shared index buffer plus its own vertices."""

    def __init__(self):
        self.name = ""
        self.index_count = 0
        self.strip = True    # triangle strip (with degenerate joins) or triangle list
        self.field = 0       # raw value after the index count (layout A: 0 strip, 1 list)
        self.bounds = None
        self.lod_min_sq = 0.0
        self.lod_max_sq = 0.0
        self.flags = 0
        self.elements = []   # (offset, type, usage, usage_index)
        self.stride = 0
        self.vertices = b""
        self.vertex_count = 0

    def attribute(self, usage, usage_index=0):
        """List of tuples for one vertex attribute, or None if the group has none."""
        for off, typ, use, idx in self.elements:
            if use == usage and idx == usage_index:
                fmt, _ = DECL_TYPES[typ]
                return [struct.unpack_from("<" + fmt, self.vertices, i * self.stride + off)
                        for i in range(self.vertex_count)]
        return None


class D8m:
    def __init__(self, data):
        self.groups = []
        self.indices = ()
        self.bounds = None
        if len(data) >= 48 and struct.unpack_from("<f", data, 12)[0] == 1.0 and \
                4 + 2 * struct.unpack_from("<I", data, 0)[0] > len(data):
            self._parse_legacy(data)
        else:
            self._parse(data)

    @classmethod
    def layout_a_at(cls, data, offset):
        """A layout A mesh embedded in another file at `offset` (e.g. a .dlh
        node). Returns (mesh, offset after it)."""
        mesh = cls.__new__(cls)
        mesh.groups, mesh.indices, mesh.bounds = [], (), None
        return mesh, mesh._parse(data, offset, whole=False)

    def _parse(self, b, o=0, whole=True):
        """Layout A: indices, groups (each with its own vertex declaration and vertices), bounds.

        Returns the offset after the mesh; with `whole`, it must be the end of `b`."""
        (count,) = struct.unpack_from("<I", b, o)
        self.indices = struct.unpack_from(f"<{count}H", b, o + 4)
        o += 4 + 2 * count
        (group_count,) = struct.unpack_from("<I", b, o)
        o += 4
        if group_count > 1000:
            raise ValueError("not a layout A mesh (implausible group count)")
        for _ in range(group_count):
            g = Group()
            o = self._read_group_header(b, o, g)
            if g.field > 1:
                raise ValueError(f"unknown primitive type {g.field}")
            g.strip = g.field == 0
            g.lod_min_sq, g.lod_max_sq, g.flags = struct.unpack_from("<ffI", b, o)
            o += 12
            (element_count,) = struct.unpack_from("<I", b, o)
            o += 4
            if element_count > 16:
                raise ValueError("implausible vertex declaration")
            for i in range(element_count):
                stream, off, typ, method, usage, usage_index = struct.unpack_from("<HHBBBB", b, o + 8 * i)
                if stream != 0xFF:
                    g.elements.append((off, typ, usage, usage_index))
            o += 8 * element_count
            g.stride, g.vertex_count = struct.unpack_from("<II", b, o)
            o += 8
            g.vertices = b[o:o + g.stride * g.vertex_count]
            o += g.stride * g.vertex_count
            self.groups.append(g)
        self.bounds = BOUNDS.unpack_from(b, o)
        o += BOUNDS.size
        if (whole and o != len(b)) or sum(g.index_count for g in self.groups) != count:
            raise ValueError("layout A mesh did not parse cleanly")
        return o

    def _parse_legacy(self, b):
        """Layout B: bounds, one shared vertex buffer (fixed 36-byte layout), indices, groups."""
        self.bounds = BOUNDS.unpack_from(b, 0)
        o = BOUNDS.size
        (vertex_count,) = struct.unpack_from("<I", b, o)
        o += 4
        vertices = b[o:o + 36 * vertex_count]
        o += 36 * vertex_count
        (count,) = struct.unpack_from("<I", b, o)
        self.indices = struct.unpack_from(f"<{count}H", b, o + 4)
        o += 4 + 2 * count
        (group_count,) = struct.unpack_from("<I", b, o)
        o += 4
        for _ in range(group_count):
            g = Group()
            o = self._read_group_header(b, o, g)  # g.field: open in this layout (maybe a base vertex)
            g.strip = True
            g.lod_min_sq, g.lod_max_sq = struct.unpack_from("<ff", b, o)  # no flags, no declaration
            o += 8
            g.elements = [(0, 2, 0, 0), (12, 2, 3, 0), (24, 4, 10, 0), (28, 1, 5, 0)]
            g.stride, g.vertex_count, g.vertices = 36, vertex_count, vertices
            self.groups.append(g)
        if o != len(b):
            raise ValueError("layout B mesh did not parse cleanly")

    @staticmethod
    def _read_group_header(b, o, g):
        g.name = b[o:o + 36].split(b"\0", 1)[0].decode("latin-1")
        g.index_count, g.field = struct.unpack_from("<II", b, o + 36)
        g.bounds = BOUNDS.unpack_from(b, o + 44)
        return o + 44 + BOUNDS.size

    def triangles(self):
        """Yield (group, (i0, i1, i2)) with indices local to the group's vertices and
        consistent winding: strips are unrolled and degenerate joins skipped."""
        start = 0
        for g in self.groups:
            idx = self.indices[start:start + g.index_count]
            if g.strip:
                for i in range(len(idx) - 2):
                    a, b, c = idx[i:i + 3]
                    if a == b or b == c or a == c:
                        continue
                    yield g, ((b, a, c) if i % 2 else (a, b, c))
            else:
                for t in range(0, len(idx) - 2, 3):
                    yield g, idx[t:t + 3]
            start += g.index_count


def write_obj(mesh, path):
    """Wavefront OBJ with one `g` per group. Layout B groups share one vertex buffer,
    which is written once."""
    with open(path, "w", encoding="ascii", newline="\n") as fh:
        first_vertex = {}  # id(vertex buffer) -> 1-based OBJ index of its first vertex
        next_index = 1
        for g in mesh.groups:
            key = id(g.vertices)
            if key in first_vertex:
                continue
            first_vertex[key] = next_index
            for p in g.attribute(0):
                fh.write("v %.6f %.6f %.6f\n" % p)
            for t in g.attribute(5) or []:
                fh.write("vt %.6f %.6f\n" % (t[0], 1.0 - t[1]))
            next_index += g.vertex_count
        current = None
        for g, tri in mesh.triangles():
            if g is not current:
                fh.write(f"g {g.name or 'group'}\n")
                current = g
            base = first_vertex[id(g.vertices)]
            fh.write("f %d %d %d\n" % tuple(i + base for i in tri))


def write_preview(mesh, path, size=256):
    """Front, side and top orthographic wireframes side by side."""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    from ddt import write_png
    pts = [p for g in mesh.groups for p in (g.attribute(0) or [])]
    lo = [min(p[i] for p in pts) for i in range(3)]
    hi = [max(p[i] for p in pts) for i in range(3)]
    span = max(hi[i] - lo[i] for i in range(3)) or 1.0
    w, h = size * 3, size
    img = bytearray(b"\x18\x18\x18\xff" * (w * h))

    def plot(x, y):
        if 0 <= x < w and 0 <= y < h:
            img[(y * w + x) * 4:(y * w + x) * 4 + 4] = b"\xe0\xe0\xe0\xff"

    def line(x0, y0, x1, y1):
        n = int(max(abs(x1 - x0), abs(y1 - y0))) + 1
        for i in range(n + 1):
            plot(int(x0 + (x1 - x0) * i / n), int(y0 + (y1 - y0) * i / n))

    views = [(0, 1), (2, 1), (0, 2)]  # x/y, z/y, x/z
    positions = {id(g): g.attribute(0) for g in mesh.groups}
    for g, tri in mesh.triangles():
        p = positions[id(g)]
        for v, (ax, ay) in enumerate(views):
            sc = [((p[i][ax] - lo[ax]) / span * (size - 8) + 4 + v * size,
                   size - 4 - (p[i][ay] - lo[ay]) / span * (size - 8)) for i in tri]
            for k in range(3):
                line(*sc[k], *sc[(k + 1) % 3])
    write_png(path, w, h, bytes(img))


def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("info")
    p.add_argument("files", nargs="+")
    for name in ("obj", "preview"):
        p = sub.add_parser(name)
        p.add_argument("file")
        p.add_argument("out")
    p = sub.add_parser("extract")
    p.add_argument("archive")
    p.add_argument("name")
    p.add_argument("out")
    p.add_argument("--names", required=True)
    a = ap.parse_args()

    if a.cmd == "extract":
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        from dat import DatArchive, name_hash
        arc = DatArchive(a.archive)
        want = name_hash(a.name)
        entry = next((e for e in arc.entries if e[0] == want), None)
        if entry is None:
            sys.exit(f"{a.name} not found in {a.archive}")
        with open(a.out, "wb") as fh:
            fh.write(arc.read(entry))
        return 0
    if a.cmd == "info":
        for f in a.files:
            with open(f, "rb") as fh:
                m = D8m(fh.read())
            print(f"{f}: {len(m.indices)} indices, {len(m.groups)} groups")
            for g in m.groups:
                layout = ", ".join(f"{USAGE_NAMES.get(u, u)}{i or ''}@{o}" for o, t, u, i in g.elements)
                print(f"  {g.name or '(unnamed)'}: {g.index_count} indices ({'strip' if g.strip else 'list'}), "
                      f"{g.vertex_count} vertices x {g.stride} B "
                      f"[{layout}] lod^2={g.lod_min_sq:g}..{g.lod_max_sq:g}")
        return 0
    with open(a.file, "rb") as fh:
        m = D8m(fh.read())
    if a.cmd == "obj":
        write_obj(m, a.out)
    else:
        write_preview(m, a.out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
