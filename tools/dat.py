"""Reader for Juiced .dat archives. Format: docs/formats/dat-archive.md

Usage: python -I tools/dat.py <archive.dat> [--list] [--extract OUT_DIR] [--names FILE]
"""
import argparse
import os
import struct
import sys
import zlib

MASK = 0xFFFFFFFF


def name_hash(name: str) -> int:
    s = name.lower().encode("latin-1", "replace")
    n = len(s)
    if n == 0:
        return 0
    h = 0
    if n != 1:
        for i in range(n - 1):
            for j in range(i, n):
                h = (h + ((s[i] + i) * (s[i] + 7) * (s[j] + 19) * (s[j] + j))) & MASK
    return h % 0xEE6B2800


class DatArchive:
    def __init__(self, path):
        self.path = path
        self.f = open(path, "rb")
        self.f.seek(0, 2)
        self.file_size = self.f.tell()
        self.f.seek(0)
        count, table = struct.unpack("<iI", self.f.read(8))
        if count < 0 or table + count * 20 > self.file_size:
            raise ValueError(f"{path}: not a Juiced .dat archive")
        self.f.seek(table)
        raw = self.f.read(count * 20)
        self.entries = [struct.unpack_from("<IIiii", raw, i * 20) for i in range(count)]

    def read(self, entry):
        h, off, nchunks, csize, size = entry
        if csize == 0:
            self.f.seek(off)
            return self.f.read(size)
        self.f.seek(off)
        chunks = [struct.unpack("<Ii", self.f.read(8)) for _ in range(nchunks)]
        out = bytearray()
        for coff, clen in chunks:
            self.f.seek(coff)
            out += zlib.decompress(self.f.read(clen))
        if len(out) != size:
            raise ValueError(f"hash {h:08X}: got {len(out)} bytes, expected {size}")
        return bytes(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("archive")
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--extract")
    ap.add_argument("--names", help="text file with one archive path per line")
    a = ap.parse_args()

    names = {}
    if a.names:
        with open(a.names, encoding="latin-1") as fh:
            for line in fh:
                line = line.strip()
                if line:
                    names.setdefault(name_hash(line), line)

    arc = DatArchive(a.archive)
    print(f"{a.archive}: {len(arc.entries)} entries")
    for e in arc.entries:
        label = names.get(e[0], f"__unknown/{e[0]:08X}")
        if a.list:
            print(f"  {e[0]:08X} off={e[1]:#010x} chunks={e[2]:4d} csize={e[3]:9d} size={e[4]:9d} {label}")
        if a.extract:
            dst = os.path.join(a.extract, label.replace("\\", os.sep))
            os.makedirs(os.path.dirname(dst) or ".", exist_ok=True)
            with open(dst, "wb") as out:
                out.write(arc.read(e))


if __name__ == "__main__":
    sys.exit(main())
