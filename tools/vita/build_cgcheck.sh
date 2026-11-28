#!/usr/bin/env bash
# cgcheck (tools/vita/cgcheck): which Cg shaders the Vita's own compiler
# takes. Builds the VPK into build/vita-cgcheck/ and, with --shaders DIR,
# writes Engstrom's shaders there as Cg (vkvita's spirv2cg, as the console
# translates them) with a list.txt of every kind at every optimisation level,
# to copy to ux0:data/cgcheck/. On Linux or WSL with VitaSDK and
# tools/vita/build_deps.sh run once.
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
export VITASDK=${VITASDK:-$HOME/vitasdk}
export PATH=$VITASDK/bin:$PATH
work=${ENGSTROM_VITA_DEPS:-$HOME/engstrom-vita-deps}
build=$here/build/vita-cgcheck
cmake -S "$here/tools/vita/cgcheck" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release > "$build.configure.log" 2>&1 ||
    { tail -20 "$build.configure.log"; exit 1; }
ninja -C "$build"

if [[ ${1:-} == --shaders ]]; then
    out=$2
    mkdir -p "$out"
    tool=$build/spirv2cg
    v=$work/vkvita
    gcc -std=gnu11 -O2 -I "$v/third_party/spirv" "$v/src/vkv_spirv.c" "$v/src/vkv_spirv_lower.c" \
        "$v/src/vkv_spirv_cg.c" "$v/tools/spirv2cg.c" -lm -o "$tool"
    # Each SPIR-V array of the compiled shaders, as a file.
    python3 - "$here/src/gfx/sdl_gpu/shaders/compiled_shaders.inc" "$out" <<'PY'
import re, sys
text = open(sys.argv[1], encoding='utf-8').read()
for name, body in re.findall(r'static const unsigned char k(\w+)Spirv\[\] = \{(.*?)\};', text, re.S):
    open(f'{sys.argv[2]}/{name}.spv', 'wb').write(bytes(int(x, 0) for x in re.findall(r'0x[0-9a-fA-F]+', body)))
PY
    : > "$out/list.txt"
    for spv in "$out"/*.spv; do
        name=$(basename "$spv" .spv)
        flag=-f
        [[ $name == *Vertex* ]] && flag=-v
        "$tool" $flag "$spv" > "$out/$name.cg"
        rm "$spv"
    done
    # Every shader at the level vkvita uses (2) first, then the others.
    for level in 2 1 0 3; do
        for cg in "$out"/*.cg; do
            name=$(basename "$cg")
            stage=f
            [[ $name == *Vertex* ]] && stage=v
            echo "$name $stage $level" >> "$out/list.txt"
        done
    done
    echo "$(wc -l < "$out/list.txt") jobs in $out/list.txt"
fi
ls -l "$build/cgcheck.vpk"
