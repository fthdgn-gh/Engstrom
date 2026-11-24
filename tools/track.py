"""Reader for Juiced track files. Format: docs/formats/track.md

  python -I tools/track.py routes <track>      # routes and their layers, from the .tdf
  python -I tools/track.py layer <file.d8g>    # sections and objects of one layer
  python -I tools/track.py check [--install DIR]  # parse every track file, report problems

<track> is a track folder name under tracks/, e.g. "Campbell Hills".
Pure Python (no dependencies besides tools/dat.py).
"""
import argparse
import collections
import glob
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from dat import DatArchive, name_hash  # noqa: E402
from d8m import D8m  # noqa: E402


# .d8g section kinds: how the objects' vertices are assembled.
KIND_TRIANGLE_LIST = 1
KIND_TRIANGLE_STRIP = 2
KIND_UNINDEXED = 3  # no index buffer; mostly 16-byte vertices (sprites, splines)
KIND_NAMES = {1: "triangle list", 2: "triangle strip", 3: "unindexed"}


def _cstr(b):
    return b.split(b"\0", 1)[0].decode("latin-1")


class Reader:
    def __init__(self, data):
        self.data, self.pos = data, 0

    def u32(self):
        (v,) = struct.unpack_from("<I", self.data, self.pos)
        self.pos += 4
        return v

    def take(self, n):
        if self.pos + n > len(self.data):
            raise ValueError(f"read of {n} bytes at {self.pos:#x} runs past the end ({len(self.data):#x})")
        b = self.data[self.pos:self.pos + n]
        self.pos += n
        return b

    def left(self):
        return len(self.data) - self.pos


# --- .tdf: track definition -------------------------------------------------

class RouteEntry:
    def __init__(self, conditions, mask2, name):
        self.conditions = conditions  # bit mask; which lighting/weather states load the file
        self.mask2 = mask2            # second bit mask; meaning open
        self.name = name              # "<layer>.lyr" (-> <track>_<layer>.d8g) or "<file>.dlh"


def read_tdf(data):
    """Return (track name, [(world name, [RouteEntry])])."""
    r = Reader(data)
    track = _cstr(r.take(32))
    routes = []
    for _ in range(r.u32()):
        world = _cstr(r.take(32))
        entries = []
        for _ in range(r.u32()):
            conditions, mask2 = r.u32(), r.u32()
            entries.append(RouteEntry(conditions, mask2, _cstr(r.take(32))))
        routes.append((world, entries))
    if r.left():
        raise ValueError(f"{r.left()} bytes after the last route")
    return track, routes


# --- .d8w: route texture directory (+ more, partly decoded) --------------------

class TextureInfo:
    def __init__(self, size, fourcc, width, height, mips, sampler, lod_bias, offset):
        self.size, self.fourcc, self.width, self.height, self.mips = size, fourcc, width, height, mips
        self.sampler = sampler    # 5 values: min, mag, mip filter (D3DTEXTUREFILTERTYPE), address u, v
        self.lod_bias = lod_bias
        self.offset = offset      # in the track's .d8t pool: textures are stored back to back

    @property
    def format(self):
        if self.fourcc == b"\x15\0\0\0":
            return "A8R8G8B8"
        return self.fourcc.decode("latin-1")


def read_d8w_textures(data):
    """Texture directory at the start of a .d8w. Returns ([TextureInfo], end offset).

    A route uses ranges ("runs") of the track-wide .d8t pool. Each run gives
    the gap from the end of the run before it (the first run: from the start
    of the pool), its byte size and its texture count, followed by that many
    48-byte records; within a run textures are stored back to back.
    """
    r = Reader(data)
    count, runs, _total = r.u32(), r.u32(), r.u32()
    textures = []
    cursor = 0
    for _ in range(runs):
        gap, run_size, run_count = r.u32(), r.u32(), r.u32()
        offset = start = cursor + gap
        for _ in range(run_count):
            size = r.u32()
            fourcc = r.take(4)
            width, height, mips = r.u32(), r.u32(), r.u32()
            sampler = tuple(r.u32() for _ in range(5))
            (lod_bias,) = struct.unpack("<f", r.take(4))
            r.u32()  # always 0
            textures.append(TextureInfo(size, fourcc, width, height, mips, sampler, lod_bias, offset))
            offset += size
        if offset - start != run_size:
            raise ValueError(f"run at {start:#x}: texture sizes sum to {offset - start:#x}, header says {run_size:#x}")
        cursor = offset
    if len(textures) != count:
        raise ValueError(f"{len(textures)} textures in runs, header says {count}")
    return textures, r.pos


def read_shadow_sets(data, instance_count):
    """Shadow-map sets after a .d8w's texture directory: [(name, [index per instance])].

    One table per time of day; one int32 per instance of the route's layers,
    counted through every .lyr entry of the .tdf in order (objects, then
    instances). Values index <track>_<name>.shd; -1 = no shadow map. The
    tables have no length field. Data after the last set is not decoded.
    """
    _, pos = read_d8w_textures(data)
    r = Reader(data)
    r.pos = pos
    sets = []
    for _ in range(r.u32()):
        name = _cstr(r.take(32))
        sets.append((name, list(struct.unpack(f"<{instance_count}i", r.take(4 * instance_count)))))
    return sets


# --- route material table (<track>_<route>.d8m inside the track .dat) ----------

class Material:
    def __init__(self, program, properties, textures):
        self.program = program        # material program id (docs/formats/material-programs.md)
        self.properties = properties  # raw value bytes, in slot order
        self.textures = textures      # indices into the route's texture directory, in slot order


def read_materials(data):
    """Return ([Material], remap). An object's material is materials[remap[object.material]]."""
    r = Reader(data)
    materials = []
    for _ in range(r.u32()):
        program = r.u32()
        properties = [r.take(r.u32()) for _ in range(r.u32())]
        textures = [struct.unpack("<i", r.take(4))[0] for _ in range(r.u32())]
        materials.append(Material(program, properties, textures))
    remap = [struct.unpack("<i", r.take(4))[0] for _ in range(r.u32())]  # -1: unused slot
    if r.left():
        raise ValueError(f"{r.left()} bytes after the remap table")
    return materials, remap


# --- .d8g: layer geometry -------------------------------------------------------

class LayerObject:
    def __init__(self):
        self.material = 0       # index into the route's remap table
        self.sphere = ()        # centre x, y, z, 1, radius (cm)
        self.ranges = ()        # three (near^2, far^2) distance pairs; the middle one is the main view
        self.declaration = b""  # Direct3D 9 vertex elements, 8 bytes each, ending with D3DDECL_END
        self.stride = 0
        self.vertices = b""
        self.indices = ()       # empty for unindexed sections
        self.instances = []     # 4x4 matrices (16 floats each)

    @property
    def vertex_count(self):
        return len(self.vertices) // self.stride if self.stride else 0


def read_d8g(data):
    """Return [(kind, [LayerObject])]. Empty layers (4 bytes, count 0) give []."""
    r = Reader(data)
    sections = []
    for _ in range(r.u32()):
        kind, count = r.u32(), r.u32()
        if kind not in KIND_NAMES:
            raise ValueError(f"unknown section kind {kind} at {r.pos - 8:#x}")
        objects = []
        for _ in range(count):
            o = LayerObject()
            o.material = r.u32()
            o.sphere = struct.unpack("<5f", r.take(20))
            raw = struct.unpack("<6f", r.take(24))
            o.ranges = (raw[0:2], raw[2:4], raw[4:6])
            elements = r.u32()
            if elements > 32:
                raise ValueError(f"implausible vertex declaration ({elements} elements) at {r.pos - 4:#x}")
            o.declaration = r.take(8 * elements)
            o.stride = r.u32()
            o.vertices = r.take(o.stride * r.u32())
            if kind != KIND_UNINDEXED:
                n = r.u32()
                o.indices = struct.unpack(f"<{n}H", r.take(2 * n))
            o.instances = [struct.unpack("<16f", r.take(64)) for _ in range(r.u32())]
            objects.append(o)
        sections.append((kind, objects))
    if r.left():
        raise ValueError(f"{r.left()} bytes after the last section")
    return sections


# --- .dlh: node hierarchies (sky, lights, dynamic objects) -----------------------

# Mesh, group and spline are certain. From the names in all 107 files: 3 are
# lights (LIGHTFLARE settings), 4 effect references (effect_steam,
# effect_helisound, ...), 6 markers (crowds, cruise-mode moves, tunnel and
# reverb zones: docs/formats/track.md).
DLH_MESH, DLH_GROUP, DLH_LIGHT, DLH_EFFECT_REF, DLH_SPLINE, DLH_MARKER = 1, 2, 3, 4, 5, 6


class DlhNode:
    def __init__(self, type_, name):
        self.type, self.name = type_, name
        self.mesh = None       # D8m (layout A) for mesh nodes; group names hold a material index
        self.data = b""        # types 3 and 4: undecoded fields
        self.marker = None     # markers: ("box", min xyz, max xyz) or ("sphere", centre xyz, radius)
        self.closed = False    # splines: closed loop
        self.knots = []        # splines: 3 points (x, y, z) per knot
        self.properties = ""   # "KEY = value" lines, e.g. TIME_OF_DAY = NOON
        self.collider = self.collidee = None  # PHYSICS props' collision meshes (read_ocd)


def read_ocd(r):
    """One .ocd collision mesh (docs/formats/car-dynamics.md), here a node's
    extra block: points, triangles (indices, normal), the leaves' triangle
    list and the sphere tree (cx, cy, cz, cw, radius, next, child, first, count)."""
    points = [struct.unpack("<3f", r.take(16)[:12]) for _ in range(r.u32())]
    tris = []
    for _ in range(r.u32()):
        i0, i1, i2, _junk, nx, ny, nz, _nw = struct.unpack("<4I4f", r.take(32))
        tris.append(((i0, i1, i2), (nx, ny, nz)))
    n = r.u32()
    leaf_tris = struct.unpack(f"<{n}I", r.take(4 * n))
    nodes = [struct.unpack("<5f12x4i", r.take(48)) for _ in range(r.u32())]
    return points, tris, leaf_tris, nodes


def read_dlh(data):
    """Return (nodes, roots); roots are (matrix, node index, children) trees."""
    r = Reader(data)
    nodes = []
    for _ in range(r.u32()):
        n = DlhNode(r.u32(), _cstr(r.take(32)))
        if n.type == DLH_MESH:
            n.mesh, r.pos = D8m.layout_a_at(data, r.pos)
        elif n.type == DLH_LIGHT:
            kind = r.u32()
            n.data = r.take({1: 16, 2: 24, 3: 16}.get(kind, 0))
        elif n.type == DLH_EFFECT_REF:
            n.data = r.take(32)
        elif n.type == DLH_MARKER:
            # Kind 1 a box (two corners), kind 2 a sphere; points (x, y, z, 1).
            kind = r.u32()
            if kind == 1:
                p = struct.unpack("<8f", r.take(32))
                n.marker = ("box", p[0:3], p[4:7])
            elif kind == 2:
                p = struct.unpack("<5f", r.take(20))
                n.marker = ("sphere", p[0:3], p[4])
        elif n.type == DLH_SPLINE:
            n.closed = r.u32() != 0
            for _ in range(r.u32()):
                p = struct.unpack("<12f", r.take(48))
                n.knots.append((p[0:3], p[4:7], p[8:11]))
        elif n.type != DLH_GROUP:
            raise ValueError(f"unknown node type {n.type}")
        flags = r.u32()  # a collision mesh per bit: MeshCollider, MeshCollidee
        n.collider = read_ocd(r) if flags & 1 else None
        n.collidee = read_ocd(r) if flags & 2 else None
        n.properties = _cstr(r.take(r.u32()))
        nodes.append(n)

    def placement(depth):
        if depth > 64:
            raise ValueError("hierarchy too deep")
        matrix = struct.unpack("<16f", r.take(64))
        index, children = r.u32(), r.u32()
        if index >= len(nodes):
            raise ValueError("node index out of range")
        return matrix, index, [placement(depth + 1) for _ in range(children)]

    roots = [placement(0) for _ in range(r.u32())]
    if r.left():
        raise ValueError(f"{r.left()} bytes after the hierarchy")
    return nodes, roots


# --- helpers ---------------------------------------------------------------------

class Track:
    """A track folder in the install: tracks/<name>/ (loose files) + tracks/<name>.dat."""

    def __init__(self, install, name):
        self.name = name
        self.folder = os.path.join(install, "tracks", name)
        self.archive = DatArchive(self._find(os.path.join(install, "tracks"), name + ".dat"))
        self.entries = {e[0]: e for e in self.archive.entries}
        self.title, self.routes = read_tdf(self.read(name + ".tdf"))

    @staticmethod
    def _find(folder, filename):
        for f in os.listdir(folder):
            if f.lower() == filename.lower():
                return os.path.join(folder, f)
        raise FileNotFoundError(os.path.join(folder, filename))

    def read(self, name):
        """A file from the track archive (names are case-insensitive)."""
        entry = self.entries.get(name_hash(name.lower()))
        if entry is None:
            raise FileNotFoundError(f"{name} in {self.name}.dat")
        return self.archive.read(entry)

    def route_base(self, world):
        """Archive base name of a route's files: '<track>_<world without .wld>'."""
        return f"{self.name}_{os.path.splitext(world)[0]}".lower()

    def layer_path(self, layer):
        """Loose .d8g file of a '<layer>.lyr' entry."""
        return self._find(self.folder, f"{self.name}_{os.path.splitext(layer)[0]}.d8g")


def track_names(install):
    folder = os.path.join(install, "tracks")
    return sorted(os.path.splitext(f)[0] for f in os.listdir(folder) if f.lower().endswith(".dat"))


def cmd_routes(a):
    t = Track(a.install, a.track)
    print(f"{t.title}: {len(t.routes)} routes")
    for world, entries in t.routes:
        print(f"  {world}")
        for e in entries:
            print(f"    conditions={e.conditions:#04x} mask2={e.mask2:#04x}  {e.name}")


def cmd_layer(a):
    with open(a.file, "rb") as f:
        sections = read_d8g(f.read())
    for kind, objects in sections:
        print(f"section: {KIND_NAMES[kind]}, {len(objects)} objects")
        for i, o in enumerate(objects[:a.limit]):
            print(f"  {i:4d} material={o.material:4d} stride={o.stride:2d} vertices={o.vertex_count:5d} "
                  f"indices={len(o.indices):5d} instances={len(o.instances):3d} radius={o.sphere[4]:.0f}")


def cmd_check(a):
    problems = []
    stats = collections.Counter()
    for name in track_names(a.install):
        try:
            t = Track(a.install, name)
        except Exception as e:  # noqa: BLE001 - report and continue
            problems.append(f"{name}: {e}")
            continue
        layers_used = set()
        instances = {}  # layer -> instance count
        shadow_maps = {}  # time of day -> entries in its .shd
        for world, entries in t.routes:
            base = t.route_base(world)
            try:
                d8w = t.read(base + ".d8w")
                textures, _ = read_d8w_textures(d8w)
                count = 0
                for e in entries:
                    if e.name.lower().endswith(".lyr"):
                        if e.name.lower() not in instances:
                            with open(t.layer_path(e.name), "rb") as f:
                                instances[e.name.lower()] = sum(
                                    len(o.instances) for _, objs in read_d8g(f.read()) for o in objs)
                        count += instances[e.name.lower()]
                for set_name, table in read_shadow_sets(d8w, count):
                    if set_name not in shadow_maps:
                        shadow_maps[set_name] = len(read_d8w_textures(t.read(f"{t.name}_{set_name}.shd"))[0])
                    if any(not -1 <= x < shadow_maps[set_name] for x in table):
                        problems.append(f"{name} {world} {set_name}: shadow map index out of range")
                    stats["shadow tables"] += 1
                materials, remap = read_materials(t.read(base + ".d8m"))
                for m in materials:
                    if any(not 0 <= x < len(textures) for x in m.textures):
                        problems.append(f"{name} {world}: texture index out of range")
                # -1 marks an unused slot.
                if any(not -1 <= x < len(materials) for x in remap):
                    problems.append(f"{name} {world}: remap index out of range")
                stats["routes"] += 1
                stats["materials"] += len(materials)
            except Exception as e:  # noqa: BLE001
                problems.append(f"{name} {world}: {e}")
            layers_used.update(e.name.lower() for e in entries if e.name.lower().endswith(".lyr"))
        for layer in sorted(layers_used):
            try:
                with open(t.layer_path(layer), "rb") as f:
                    sections = read_d8g(f.read())
                stats["layers"] += 1
                for kind, objects in sections:
                    stats[KIND_NAMES[kind] + " objects"] += len(objects)
            except Exception as e:  # noqa: BLE001
                problems.append(f"{name} {layer}: {e}")
        for f in sorted(os.listdir(t.folder)):
            if f.lower().endswith(".dlh"):
                try:
                    with open(os.path.join(t.folder, f), "rb") as fh:
                        read_dlh(fh.read())
                    stats[".dlh decoded"] += 1
                except ValueError as e:
                    problems.append(f"{name} {f}: {e}")
    print(", ".join(f"{v} {k}" for k, v in stats.items()))
    for p in problems:
        print("  " + p)
    print(f"{len(problems)} problem(s)")
    return 1 if problems else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--install", default=os.environ.get("ENGSTROM_GAME_DIR"),
                    help="game install folder (default: $ENGSTROM_GAME_DIR)")
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("routes")
    p.add_argument("track")
    p = sub.add_parser("layer")
    p.add_argument("file")
    p.add_argument("--limit", type=int, default=20)
    sub.add_parser("check")
    a = ap.parse_args()
    if not a.install:
        ap.error("give the game install folder with --install or ENGSTROM_GAME_DIR")
    return {"routes": cmd_routes, "layer": cmd_layer, "check": cmd_check}[a.cmd](a) or 0


if __name__ == "__main__":
    sys.exit(main())
