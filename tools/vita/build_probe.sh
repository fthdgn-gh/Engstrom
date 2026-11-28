#!/usr/bin/env bash
# The Vita probe (tools/vita/probe): VPKs in build/vita-probe/. On Linux or
# WSL with VitaSDK installed (VITASDK set, or ~/vitasdk).
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
export VITASDK=${VITASDK:-$HOME/vitasdk}
export PATH=$VITASDK/bin:$PATH
build=${ENGSTROM_VITA_PROBE_BUILD:-$here/build/vita-probe}
cmake -S "$here/tools/vita/probe" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release
ninja -C "$build"
ls -l "$build"/*.vpk
