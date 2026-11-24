"""Reader for Juiced .boh model hierarchies. Format: docs/formats/boh-model.md

  python -I tools/boh.py tree <file.boh> [...]
  python -I tools/boh.py tree <archive.dat> <name> --names FILE   (e.g. cars/350z.dat models/350z_stock.boh)

Pure Python (no dependencies).
"""
import argparse
import os
import struct
import sys

NODE_MESH = 0
NODE_LIGHT = 2


class Node:
    def __init__(self):
        self.name = ""
        self.matrix = ()        # 16 floats; translation in elements 3, 7, 11
        self.type = NODE_MESH
        self.mesh = ""          # mesh nodes: mesh name, or "NONE" for an empty attachment point
        self.properties = {}    # light nodes: KEY=value text, parsed
        self.children = []

    @property
    def translation(self):
        return self.matrix[3], self.matrix[7], self.matrix[11]


def _cstr(b):
    return b.split(b"\0", 1)[0].decode("latin-1")


def read_boh(data):
    """Return the root Node. Nodes are stored depth-first, each followed by its child count."""
    pos = 0

    def read_node():
        nonlocal pos
        n = Node()
        n.name = _cstr(data[pos:pos + 32])
        n.matrix = struct.unpack_from("<16f", data, pos + 32)
        (n.type,) = struct.unpack_from("<I", data, pos + 96)
        pos += 100
        if n.type == NODE_MESH:
            n.mesh = _cstr(data[pos:pos + 32])
            pos += 32
        elif n.type == NODE_LIGHT:
            (length,) = struct.unpack_from("<I", data, pos)
            text = data[pos + 4:pos + 4 + length].decode("latin-1")
            for line in text.splitlines():
                if "=" in line:
                    key, value = line.split("=", 1)
                    n.properties[key.strip()] = value.strip()
            pos += 4 + length
        else:
            raise ValueError(f"unknown node type {n.type} at node '{n.name}'")
        (child_count,) = struct.unpack_from("<I", data, pos)
        pos += 4
        n.children = [read_node() for _ in range(child_count)]
        return n

    root = read_node()
    if pos != len(data):
        raise ValueError(f"{len(data) - pos} bytes left after the hierarchy")
    return root


def print_tree(node, depth=0):
    x, y, z = node.translation
    where = f"  at ({x:.1f}, {y:.1f}, {z:.1f})" if (x, y, z) != (0, 0, 0) else ""
    if node.type == NODE_LIGHT:
        what = f"light {node.properties.get('LIGHTFLARE', '?')}"
    elif node.mesh.lower() == "none":  # any case: the RX-8's wheel nodes say "none"
        what = "attachment point"
    else:
        what = f"mesh {node.mesh}"
    print(f"{'  ' * depth}{node.name}: {what}{where}")
    for c in node.children:
        print_tree(c, depth + 1)


def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("tree")
    p.add_argument("paths", nargs="+")
    p.add_argument("--names", help="with <archive.dat> <name>: the path list used to resolve names")
    a = ap.parse_args()
    if a.paths[0].lower().endswith(".dat"):
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        from dat import DatArchive, name_hash
        arc = DatArchive(a.paths[0])
        want = name_hash(a.paths[1].replace("/", "\\"))
        entry = next((e for e in arc.entries if e[0] == want), None)
        if entry is None:
            sys.exit(f"{a.paths[1]} not found in {a.paths[0]}")
        print_tree(read_boh(arc.read(entry)))
        return 0
    for f in a.paths:
        with open(f, "rb") as fh:
            print(f"== {f}")
            print_tree(read_boh(fh.read()))
    return 0


if __name__ == "__main__":
    sys.exit(main())
