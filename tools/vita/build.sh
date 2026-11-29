#!/usr/bin/env bash
# Engstrom for the PS Vita (homebrew; docs/port/vita.md): VPKs in
# build/vita/. On Linux or WSL with VitaSDK (VITASDK set, or ~/vitasdk); for
# the vkvita route also the dependencies built by tools/vita/build_deps.sh.
#
#   tools/vita/build.sh [--profile] [target...]    default: gfxcheck.vpk-vpk (vita.cmake names a VPK <app>.vpk-vpk)
#
# --profile: the vitaGL backend measures its draws (src/gfx/vitagl/draw_profile.h),
# in build/vita-profile.
#
# ENGSTROM_DEV_TOOLS=OFF: without the developer tools and testing options, as
# the desktops' release builds (CI's Vita build); on by default.
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
export VITASDK=${VITASDK:-$HOME/vitasdk}
export PATH=$VITASDK/bin:$PATH
deps=${ENGSTROM_VITA_DEPS:-$HOME/engstrom-vita-deps}/prefix
build=${ENGSTROM_VITA_BUILD:-$here/build/vita}
profile=OFF
if [[ ${1:-} == --profile ]]; then
    profile=ON
    build=${ENGSTROM_VITA_BUILD:-$here/build/vita-profile}
    shift
fi
targets=("$@")
(( ${#targets[@]} )) || targets=(gfxcheck.vpk-vpk)

# ENGSTROM_VITA_GFX=sdl_gpu: the vkvita route (its own build folder), which
# needs tools/vita/build_deps.sh run first; vitagl (the default) does not.
gfx=${ENGSTROM_VITA_GFX:-vitagl}
extra=()
if [[ $gfx == sdl_gpu ]]; then
    build=${ENGSTROM_VITA_BUILD:-$here/build/vita-vkvita}
    [[ -f $deps/lib/libvkvita.a && -f $deps/lib/libSDL3.a ]] ||
        { echo "no vkvita/SDL3 in $deps: run tools/vita/build_deps.sh first" >&2; exit 1; }
    extra=(-DENGSTROM_VITA_DEPS="$deps")
fi
cmake -S "$here" -B "$build" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" \
    -DCMAKE_BUILD_TYPE=Release -DENGSTROM_DEV_TOOLS="${ENGSTROM_DEV_TOOLS:-ON}" -DENGSTROM_GFX="$gfx" -DENGSTROM_VITAGL_PROFILE=$profile "${extra[@]}" > "$build.configure.log" 2>&1 ||
    { tail -30 "$build.configure.log"; exit 1; }
ninja -C "$build" "${targets[@]}"
find "$build" -name '*.vpk' -newer "$build.configure.log" -print
