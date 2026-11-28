#!/usr/bin/env bash
# glbench (tools/vita/glbench): what a draw costs through vitaGL. Builds the
# VPK into build/vita-glbench/. On Linux or WSL with VitaSDK (vitaGL ships
# with it). Results go to ux0:data/glbench/results.txt on the console.
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
export VITASDK=${VITASDK:-$HOME/vitasdk}
export PATH=$VITASDK/bin:$PATH
build=$here/build/vita-glbench
cmake -S "$here/tools/vita/glbench" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release > "$build.configure.log" 2>&1 ||
    { tail -20 "$build.configure.log"; exit 1; }
ninja -C "$build"
ls -l "$build/glbench.vpk"
