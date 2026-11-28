#!/usr/bin/env bash
# vglcheck (tools/vita/vglcheck): Engstrom's shaders through vitaGL. Builds
# the VPK into build/vita-vglcheck/ and the shaders as Cg into
# build/vita-vglcheck/cg/ (tools/vita/build_cgcheck.sh --shaders), to copy to
# ux0:data/vglcheck/. Results: ux0:data/vglcheck/results.txt.
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
export VITASDK=${VITASDK:-$HOME/vitasdk}
export PATH=$VITASDK/bin:$PATH
build=$here/build/vita-vglcheck
cmake -S "$here/tools/vita/vglcheck" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release > "$build.configure.log" 2>&1 ||
    { tail -20 "$build.configure.log"; exit 1; }
ninja -C "$build"
"$here/tools/vita/build_cgcheck.sh" --shaders "$build/cg" > /dev/null
ls -l "$build/vglcheck.vpk"
