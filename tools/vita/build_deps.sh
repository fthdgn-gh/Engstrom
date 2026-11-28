#!/usr/bin/env bash
# The Vita's graphics dependencies: vkvita (Vulkan over GXM, with our patches
# in tools/vita/patches/) and SDL3 with its Vulkan driver, at the revisions
# in tools/vita/pins.sh, installed into $ENGSTROM_VITA_DEPS/prefix (default
# ~/engstrom-vita-deps). On Linux or WSL
# with VitaSDK (VITASDK set, or ~/vitasdk). Build in the Linux file system:
# a Windows checkout's CRLF line endings break vkvita's scripts.
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
# shellcheck source=tools/vita/pins.sh
source "$here/tools/vita/pins.sh"
export VITASDK=${VITASDK:-$HOME/vitasdk}
export PATH=$VITASDK/bin:$PATH
work=${ENGSTROM_VITA_DEPS:-$HOME/engstrom-vita-deps}
prefix=$work/prefix
toolchain=$VITASDK/share/vita.toolchain.cmake
step() { printf '\n==> %s\n' "$*"; }
die() { printf 'BUILD STOPPED: %s\n' "$*" >&2; exit 1; }

# A clone of $1 at revision $3 in $2 (fetched again only when the pin moves).
checkout() {
    local url=$1 dir=$2 rev=$3
    [[ -d $dir/.git ]] || git -c core.autocrlf=false clone -q "$url" "$dir"
    if [[ $(git -C "$dir" rev-parse HEAD) != "$rev" ]]; then
        git -C "$dir" fetch -q origin
        git -C "$dir" -c advice.detachedHead=false checkout -q --force "$rev"
    fi
}

mkdir -p "$work"
[[ -f $toolchain ]] || die "no VitaSDK at $VITASDK"

step "1. vkvita at ${VKVITA_REV:0:12}, with tools/vita/patches/vkvita-*.patch"
checkout "$VKVITA_URL" "$work/vkvita" "$VKVITA_REV"
git -C "$work/vkvita" submodule update -q --init --recursive
# Our patches (cube map faces as render targets), on a clean tree each run.
git -C "$work/vkvita" checkout -q --force .
for patch in "$here"/tools/vita/patches/vkvita-*.patch; do
    git -C "$work/vkvita" apply "$patch" || die "$(basename "$patch") did not apply to vkvita"
done
cmake -S "$work/vkvita" -B "$work/vkvita-build" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$toolchain" \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix" -DVKV_WITH_SHARK=ON -DVKV_ENABLE_DEBUG=ON \
    -DVKV_BUILD_SAMPLES=ON > "$work/vkvita-configure.log" 2>&1 ||
    { tail -30 "$work/vkvita-configure.log"; die "vkvita configure"; }
ninja -C "$work/vkvita-build" > "$work/vkvita-build.log" 2>&1 ||
    { grep -E "error|FAILED" "$work/vkvita-build.log" | head -30; die "vkvita build"; }
ninja -C "$work/vkvita-build" install > /dev/null

step "2. SDL $SDL_TAG at ${SDL_REV:0:12} with vkvita's Vulkan patch"
checkout https://github.com/libsdl-org/SDL.git "$work/sdl" "$SDL_REV"
# An earlier run's patch off (its new files too), then on again.
git -C "$work/sdl" checkout -q --force .
git -C "$work/sdl" clean -fdq
git -C "$work/sdl" apply "$work/vkvita/patches/sdl3-vita-vulkan.patch" || die "vkvita's SDL patch did not apply"
cmake -S "$work/sdl" -B "$work/sdl-build" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$toolchain" -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$prefix" -DCMAKE_PREFIX_PATH="$prefix" -DSDL_VULKAN=ON -DSDL_SHARED=OFF -DSDL_STATIC=ON \
    -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF > "$work/sdl-configure.log" 2>&1 ||
    { tail -30 "$work/sdl-configure.log"; die "SDL configure"; }
ninja -C "$work/sdl-build" > "$work/sdl-build.log" 2>&1 ||
    { grep -E "error|FAILED" "$work/sdl-build.log" | head -30; die "SDL build"; }
config=$(find "$work/sdl-build" -name SDL_build_config.h -path '*build_config*' | head -1)
for define in SDL_VIDEO_VULKAN SDL_GPU_VULKAN SDL_VIDEO_DRIVER_VITA; do
    grep -q "^#define $define 1" "$config" || die "$define is not on in $config"
done
ninja -C "$work/sdl-build" install > /dev/null

step "3. vkvita's samples again, now with SDL3 + Vulkan (sdl3_gpu)"
# SDL3_DIR named: the toolchain's search root would find VitaSDK's own SDL3, without Vulkan.
cmake "$work/vkvita-build" -U SDL3_DIR -DSDL3_DIR="$prefix/lib/cmake/SDL3" > /dev/null
grep -q "^SDL3_DIR:[A-Z]*=$prefix/" "$work/vkvita-build/CMakeCache.txt" || die "the samples did not take $prefix's SDL3"
ninja -C "$work/vkvita-build" > "$work/vkvita-build.log" 2>&1 ||
    { grep -E "error|FAILED" "$work/vkvita-build.log" | head -30; die "vkvita samples"; }
find "$work/vkvita-build/samples" -name '*.vpk' -printf '%P\n' | sort
echo "deps: $prefix"
