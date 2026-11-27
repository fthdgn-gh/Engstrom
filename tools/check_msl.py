"""Compile the Metal shaders embedded in compiled_shaders.inc with Apple's
Metal compiler, to catch errors before a Mac runs them (macOS only; CI).

  python3 -I tools/check_msl.py

Each k<Name>Msl array (tools/compile_shaders.py) is written out as a .metal
file and compiled with `xcrun -sdk macosx metal -c`. Exits non-zero on the
first that fails.
"""
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
INC = os.path.join(ROOT, "src", "gfx", "sdl_gpu", "shaders", "compiled_shaders.inc")
ARRAY = re.compile(r"static const unsigned char (k\w+Msl)\[\] = \{(.*?)\};", re.S)


def main():
    with open(INC, encoding="ascii") as fh:
        text = fh.read()
    shaders = [(name, bytes(int(b, 16) for b in re.findall(r"0x([0-9a-f]{2})", body)))
               for name, body in ARRAY.findall(text)]
    if not shaders:
        sys.exit("no Metal shaders in " + INC)
    with tempfile.TemporaryDirectory() as tmp:
        for name, source in shaders:
            path = os.path.join(tmp, name + ".metal")
            with open(path, "wb") as fh:
                fh.write(source)
            cmd = ["xcrun", "-sdk", "macosx", "metal", "-std=macos-metal2.1", "-c", path,
                   "-o", os.path.join(tmp, name + ".air")]
            result = subprocess.run(cmd, capture_output=True, text=True)
            if result.returncode != 0:
                sys.exit(f"{name}: the Metal compiler failed:\n{result.stderr}")
            print(f"{name}: ok")


if __name__ == "__main__":
    main()
