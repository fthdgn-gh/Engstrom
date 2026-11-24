"""Disassemble the shaders inside Juiced's compiled effects (effects.dat, *.fxo).

  python -I tools/fxo_dump.py <file.fxo> [...]
  python -I tools/fxo_dump.py --archive GAME/effects.dat --names FileNames.list [--match carglass]

An .fxo is a compiled Direct3D 9 effect (fx_2_0, magic 01 09 FF FE). This
tool does not decode the effect container; it prints the readable names in
it (parameters, techniques) and finds every embedded vertex/pixel shader by
its version token (vs: 0xFFFExxyy, ps: 0xFFFFxxyy) up to the end token
0x0000FFFF, then disassembles it with D3DDisassemble.

Windows only: uses d3dcompiler_47.dll, which ships with Windows.
"""
import argparse
import ctypes
import os
import re
import struct
import sys

END_TOKEN = 0x0000FFFF


def find_shaders(data):
    """(offset, version string, bytes) for each embedded shader."""
    out = []
    for o in range(0, len(data) - 8, 4):
        (tok,) = struct.unpack_from("<I", data, o)
        kind = tok >> 16
        major, minor = (tok >> 8) & 0xFF, tok & 0xFF
        if kind not in (0xFFFE, 0xFFFF) or major not in (1, 2, 3) or minor > 4:
            continue
        # Walk to the end token on a 4-byte grid.
        for e in range(o + 4, len(data) - 3, 4):
            if struct.unpack_from("<I", data, e)[0] == END_TOKEN:
                blob = data[o:e + 4]
                out.append((o, f"{'vs' if kind == 0xFFFE else 'ps'}_{major}_{minor}", blob))
                break
    # Drop matches nested inside an earlier shader (comment blocks can contain tokens).
    result, end = [], -1
    for o, v, b in out:
        if o >= end:
            result.append((o, v, b))
            end = o + len(b)
    return result


def disassemble(blob):
    try:
        lib = ctypes.WinDLL("d3dcompiler_47.dll")
    except OSError:
        return "(d3dcompiler_47.dll not available: Windows only)"
    out = ctypes.c_void_p()
    hr = lib.D3DDisassemble(ctypes.c_char_p(blob), ctypes.c_size_t(len(blob)), 0, None, ctypes.byref(out))
    if hr != 0 or not out.value:
        return f"(D3DDisassemble failed: 0x{hr & 0xFFFFFFFF:08x})"
    # ID3DBlob: vtable[3] = GetBufferPointer, vtable[4] = GetBufferSize, vtable[2] = Release
    vtbl = ctypes.cast(ctypes.cast(out, ctypes.POINTER(ctypes.c_void_p))[0], ctypes.POINTER(ctypes.c_void_p))
    proto = ctypes.WINFUNCTYPE(ctypes.c_void_p, ctypes.c_void_p)
    ptr = proto(vtbl[3])(out)
    size = ctypes.WINFUNCTYPE(ctypes.c_size_t, ctypes.c_void_p)(vtbl[4])(out)
    text = ctypes.string_at(ptr, size).decode("latin-1").rstrip("\0")
    ctypes.WINFUNCTYPE(ctypes.c_ulong, ctypes.c_void_p)(vtbl[2])(out)
    return text


def dump(name, data):
    print(f"=== {name} ({len(data)} bytes)")
    strings = [m.group().decode() for m in re.finditer(rb"[\x20-\x7e]{3,}", data)]
    print("names:", ", ".join(dict.fromkeys(strings)))
    for o, version, blob in find_shaders(data):
        print(f"\n--- {version} at 0x{o:x}, {len(blob)} bytes")
        print(disassemble(blob))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("files", nargs="*")
    ap.add_argument("--archive")
    ap.add_argument("--names")
    ap.add_argument("--match", default="")
    a = ap.parse_args()
    for f in a.files:
        with open(f, "rb") as fh:
            dump(os.path.basename(f), fh.read())
    if a.archive:
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        from dat import DatArchive, name_hash
        arc = DatArchive(a.archive)
        by_hash = {e[0]: e for e in arc.entries}
        with open(a.names, encoding="latin-1") as fh:
            for line in fh:
                n = line.strip()
                if n.lower().endswith(".fxo") and a.match.lower() in n.lower() and name_hash(n) in by_hash:
                    dump(n, arc.read(by_hash[name_hash(n)]))


if __name__ == "__main__":
    sys.exit(main())
