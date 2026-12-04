#!/usr/bin/env bash
# Engstrom for the Switch 2 (homebrew; docs/port/switch2.md): the NRO,
# build/switch2/src/apps/engstrom/engstrom.nro, with config/ and data/ in its
# romfs. On Linux or WSL with devkitPro (DEVKITPRO set, or /opt/devkitpro)
# and the dependencies of tools/switch2/build_deps.sh; FFmpeg (movies) from
# tools/switch2/build_ffmpeg.sh when built.
#
#   tools/switch2/build.sh [target...]    default: engstrom_nro
#
# ENGSTROM_DEV_TOOLS=OFF: without the developer tools and testing options, as
# the desktops' release builds (CI's); on by default.
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
deps=${ENGSTROM_SWITCH2_DEPS:-$HOME/engstrom-switch2-deps}/prefix
build=${ENGSTROM_SWITCH2_BUILD:-$here/build/switch2}
targets=("$@")
(( ${#targets[@]} )) || targets=(engstrom_nro)
[[ -f $deps/lib/libSDL3.a ]] || { echo "no SDL3 in $deps: run tools/switch2/build_deps.sh first" >&2; exit 1; }
cmake -S "$here" -B "$build" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/libounce/cmake/Switch2.cmake" \
    -DCMAKE_BUILD_TYPE=Release -DENGSTROM_DEV_TOOLS="${ENGSTROM_DEV_TOOLS:-ON}" -DENGSTROM_SWITCH2_DEPS="$deps" \
    > "$build.configure.log" 2>&1 || { tail -30 "$build.configure.log"; exit 1; }
grep "Movies:" "$build.configure.log" || true
ninja -C "$build" "${targets[@]}"
find "$build" -name '*.nro' -newer "$build.configure.log" -print
