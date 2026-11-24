"""Reader for Juiced audio banks (audio/**/<bank>.dat). Format: docs/formats/audio-banks.md

Usage: python -I tools/audiobank.py <bank.dat> [--extract OUT_DIR]
       (--extract writes .wav files for sampled banks)
"""
import argparse
import os
import struct
import sys

REC = 164


def read_bank(path):
    with open(path, "rb") as f:
        d = f.read()
    (n,) = struct.unpack_from("<I", d, 0)
    base = 4 + n * REC
    streamed = os.path.exists(os.path.splitext(path)[0] + ".dsb")
    if n == 0 or base > len(d):
        raise ValueError(f"{path}: not an audio bank")
    out = []
    for k in range(n):
        o = 4 + k * REC
        size, fsize = struct.unpack_from("<II", d, o)
        fmt = d[o + 8:o + 8 + fsize]
        off, = struct.unpack_from("<I", d, o + 136)
        start, = struct.unpack_from("<I", d, o + 144)
        name = d[o + 148:o + 164].split(b"\0", 1)[0].decode("latin-1")
        if streamed:  # audio lives in <bank>.dsb
            if fmt[:4] == b"wmax":   # music: whole seconds
                dur, st = float(size), float(start)
            else:                    # speech: float32 seconds
                dur, = struct.unpack_from("<f", d, o)
                st, = struct.unpack_from("<f", d, o + 144)
            out.append(dict(kind="stream", name=name, start_s=st, duration_s=dur))
            continue
        if off < base or off + size > len(d):
            raise ValueError(f"{path}: sample {k} ({name}) out of range")
        out.append(dict(kind="sample", name=name, fmt=fmt, offset=off, size=size,
                        pcm=d[off:off + size]))
    return out


def wav_bytes(fmt, pcm):
    fmt16 = fmt[:16] if fmt[:2] == b"\x01\x00" else fmt  # plain PCM -> 16-byte fmt chunk
    body = b"WAVE" + b"fmt " + struct.pack("<I", len(fmt16)) + fmt16
    body += b"data" + struct.pack("<I", len(pcm)) + pcm
    return b"RIFF" + struct.pack("<I", len(body)) + body


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("bank")
    ap.add_argument("--extract")
    a = ap.parse_args()
    for i, s in enumerate(read_bank(a.bank)):
        if s["kind"] == "stream":
            print(f"{i:3d} {s['name']:16s} stream start={s['start_s']}s duration={s['duration_s']}s")
            continue
        tag, ch, rate, _, _, bits = struct.unpack_from("<HHIIHH", s["fmt"])
        print(f"{i:3d} {s['name']:16s} tag={tag} ch={ch} rate={rate} bits={bits} "
              f"size={s['size']} off={s['offset']:#x}")
        if a.extract:
            os.makedirs(a.extract, exist_ok=True)
            with open(os.path.join(a.extract, f"{i:03d}_{s['name'] or 'unnamed'}.wav"), "wb") as fh:
                fh.write(wav_bytes(s["fmt"], s["pcm"]))


if __name__ == "__main__":
    sys.exit(main())
