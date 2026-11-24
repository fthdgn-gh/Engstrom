"""Reader for Juiced .ddt textures. Format: docs/formats/ddt-texture.md

  python -I tools/ddt.py info  <file.ddt> [...]
  python -I tools/ddt.py png   <file.ddt> <out.png>      (top mip level)
  python -I tools/ddt.py dump  <archive.dat> <out_dir> --names FILE [--match TEXT] [--limit N]

Pure Python (no dependencies); decoding is slow but fine for inspection.
"""
import argparse
import os
import struct
import sys
import zlib

HEADER = struct.Struct("<4sIII5IfI")  # 44 bytes
FORMAT_NAMES = {b"DXT1": "DXT1", b"DXT3": "DXT3", b"DXT5": "DXT5", 21: "A8R8G8B8", 22: "X8R8G8B8"}


def format_key(code):
    return code if code[:3] == b"DXT" else struct.unpack("<I", code)[0]


def level_size(key, w, h):
    bw, bh = max(1, (w + 3) // 4), max(1, (h + 3) // 4)
    if key == b"DXT1":
        return bw * bh * 8
    if key in (b"DXT3", b"DXT5"):
        return bw * bh * 16
    if key in (21, 22):
        return w * h * 4
    return None


class Ddt:
    def __init__(self, data):
        if len(data) < HEADER.size:
            raise ValueError("file shorter than the 44-byte header")
        (code, self.width, self.height, self.mip_count,
         self.min_filter, self.mag_filter, self.mip_filter, self.address_u, self.address_v,
         self.lod_bias, self.unknown) = HEADER.unpack_from(data)
        self.format = format_key(code)
        self.levels = []  # (width, height, bytes) for every level actually stored
        offset, w, h = HEADER.size, self.width, self.height
        for _ in range(self.mip_count):
            size = level_size(self.format, w, h)
            if size is None or offset + size > len(data):
                break
            self.levels.append((w, h, data[offset:offset + size]))
            offset += size
            w, h = max(1, w // 2), max(1, h // 2)
        self.padding = len(data) - offset

    @property
    def format_name(self):
        return FORMAT_NAMES.get(self.format, f"unknown({self.format})")

    def rgba(self, level=0):
        """Decode one level to RGBA bytes (row-major, top row first)."""
        w, h, raw = self.levels[level]
        if self.format in (21, 22):
            out = bytearray(w * h * 4)
            for i in range(w * h):
                b, g, r, a = raw[i * 4:i * 4 + 4]
                out[i * 4:i * 4 + 4] = bytes((r, g, b, 255 if self.format == 22 else a))
            return bytes(out)
        if self.format in (b"DXT1", b"DXT5"):
            return decode_dxt(raw, w, h, self.format)
        raise ValueError(f"decoding {self.format_name} is not supported")


def _rgb565(c):
    r, g, b = (c >> 11) & 31, (c >> 5) & 63, c & 31
    return (r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2)


def decode_dxt(raw, w, h, fmt):
    out = bytearray(w * h * 4)
    block = 8 if fmt == b"DXT1" else 16
    bw, bh = max(1, (w + 3) // 4), max(1, (h + 3) // 4)
    for by in range(bh):
        for bx in range(bw):
            o = (by * bw + bx) * block
            alpha = None
            if fmt == b"DXT5":
                a0, a1 = raw[o], raw[o + 1]
                bits = int.from_bytes(raw[o + 2:o + 8], "little")
                pal = [a0, a1]
                if a0 > a1:
                    pal += [((6 - i) * a0 + (i + 1) * a1) // 7 for i in range(6)]
                else:
                    pal += [((4 - i) * a0 + (i + 1) * a1) // 5 for i in range(4)] + [0, 255]
                alpha = [pal[(bits >> (3 * i)) & 7] for i in range(16)]
                o += 8
            c0, c1, idx = struct.unpack_from("<HHI", raw, o)
            p0, p1 = _rgb565(c0), _rgb565(c1)
            if c0 > c1 or fmt != b"DXT1":
                cols = [p0 + (255,), p1 + (255,),
                        tuple((2 * a + b) // 3 for a, b in zip(p0, p1)) + (255,),
                        tuple((a + 2 * b) // 3 for a, b in zip(p0, p1)) + (255,)]
            else:
                cols = [p0 + (255,), p1 + (255,), tuple((a + b) // 2 for a, b in zip(p0, p1)) + (255,), (0, 0, 0, 0)]
            for i in range(16):
                x, y = bx * 4 + (i & 3), by * 4 + (i >> 2)
                if x < w and y < h:
                    r, g, b, a = cols[(idx >> (2 * i)) & 3]
                    if alpha is not None:
                        a = alpha[i]
                    p = (y * w + x) * 4
                    out[p:p + 4] = bytes((r, g, b, a))
    return bytes(out)


def write_png(path, w, h, rgba):
    rows = b"".join(b"\0" + rgba[y * w * 4:(y + 1) * w * 4] for y in range(h))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(rows, 6)) + chunk(b"IEND", b"")
    with open(path, "wb") as fh:
        fh.write(png)


def describe(name, t):
    return (f"{name}: {t.format_name} {t.width}x{t.height} mips={t.mip_count} stored={len(t.levels)} "
            f"filters={t.min_filter}/{t.mag_filter}/{t.mip_filter} address={t.address_u}/{t.address_v} "
            f"lodBias={t.lod_bias:g} unknown={t.unknown:#x} padding={t.padding}")


def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("info")
    p.add_argument("files", nargs="+")
    p = sub.add_parser("png")
    p.add_argument("file")
    p.add_argument("out")
    p = sub.add_parser("dump")
    p.add_argument("archive")
    p.add_argument("out_dir")
    p.add_argument("--names", required=True)
    p.add_argument("--match", default="")
    p.add_argument("--limit", type=int, default=0)
    a = ap.parse_args()

    if a.cmd == "info":
        for f in a.files:
            with open(f, "rb") as fh:
                print(describe(f, Ddt(fh.read())))
    elif a.cmd == "png":
        with open(a.file, "rb") as fh:
            t = Ddt(fh.read())
        write_png(a.out, t.levels[0][0], t.levels[0][1], t.rgba(0))
    else:
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        from dat import DatArchive, name_hash
        names = {}
        with open(a.names, encoding="latin-1") as fh:
            for line in fh:
                line = line.strip()
                if line:
                    names.setdefault(name_hash(line), line)
        arc = DatArchive(a.archive)
        os.makedirs(a.out_dir, exist_ok=True)
        done = 0
        for e in arc.entries:
            n = names.get(e[0], "")
            if not n.lower().endswith(".ddt") or a.match.lower() not in n.lower():
                continue
            t = Ddt(arc.read(e))
            print(describe(n, t))
            try:
                rgba = t.rgba(0)
            except ValueError as err:
                print(f"  skipped: {err}")
                continue
            out = os.path.join(a.out_dir, os.path.basename(n.replace("\\", "/"))[:-4] + ".png")
            write_png(out, t.levels[0][0], t.levels[0][1], rgba)
            done += 1
            if a.limit and done >= a.limit:
                break


if __name__ == "__main__":
    sys.exit(main())
