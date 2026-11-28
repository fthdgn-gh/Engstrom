#!/usr/bin/env bash
# Engstrom for the PS Vita (homebrew; docs/port/vita.md): VPKs in
# build/vita/. On Linux or WSL with VitaSDK (VITASDK set, or ~/vitasdk) and
# the dependencies built once by tools/vita/build_deps.sh.
#
#   tools/vita/build.sh [target...]    default: gfxcheck.vpk-vpk (vita.cmake names a VPK <app>.vpk-vpk)
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
export VITASDK=${VITASDK:-$HOME/vitasdk}
export PATH=$VITASDK/bin:$PATH
deps=${ENGSTROM_VITA_DEPS:-$HOME/engstrom-vita-deps}/prefix
build=${ENGSTROM_VITA_BUILD:-$here/build/vita}
targets=("$@")
(( ${#targets[@]} )) || targets=(gfxcheck.vpk-vpk)

[[ -f $deps/lib/libvkvita.a && -f $deps/lib/libSDL3.a ]] ||
    { echo "no vkvita/SDL3 in $deps: run tools/vita/build_deps.sh first" >&2; exit 1; }
cmake -S "$here" -B "$build" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" \
    -DCMAKE_BUILD_TYPE=Release -DENGSTROM_DEV_TOOLS=ON -DENGSTROM_VITA_DEPS="$deps" > "$build.configure.log" 2>&1 ||
    { tail -30 "$build.configure.log"; exit 1; }
ninja -C "$build" "${targets[@]}"
find "$build" -name '*.vpk' -newer "$build.configure.log" -printf '%p\n'
