#!/usr/bin/env bash
# The Switch 2's dependencies (docs/port/switch2.md), at the revisions in
# tools/switch2/pins.sh: ouncebrew's libounce and OunceVK installed into
# devkitPro (checked against their SHA-256), and SDL3 (sdl3-nx with
# tools/switch2/patches/sdl3-nx-switch2.patch) installed into
# $ENGSTROM_SWITCH2_DEPS/prefix (default ~/engstrom-switch2-deps). On Linux or
# WSL with devkitPro's devkitA64 and switch-dev (DEVKITPRO set, or /opt/devkitpro).
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
# shellcheck source=tools/switch2/pins.sh
source "$here/tools/switch2/pins.sh"
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
work=${ENGSTROM_SWITCH2_DEPS:-$HOME/engstrom-switch2-deps}
prefix=$work/prefix
toolchain=$DEVKITPRO/libounce/cmake/Switch2.cmake
step() { printf '\n==> %s\n' "$*"; }
die() { printf 'BUILD STOPPED: %s\n' "$*" >&2; exit 1; }
mkdir -p "$work"
[[ -d $DEVKITPRO/devkitA64 ]] || die "no devkitA64 in $DEVKITPRO"

step "1. libounce and OunceVK"
if [[ -f $toolchain && -f $DEVKITPRO/portlibs/switch2/lib/libouncevk.a ]]; then
    echo "already in $DEVKITPRO"
else
    command -v dkp-pacman > /dev/null || die "no libounce in $DEVKITPRO and no dkp-pacman to install it"
    for pkg in "$LIBOUNCE_PKG:$LIBOUNCE_SHA256" "$OUNCEVK_PKG:$OUNCEVK_SHA256"; do
        file=${pkg%%:*} sum=${pkg##*:}
        curl -fsSL -o "$work/$file" "$OUNCEBREW_URL/$file"
        echo "$sum  $work/$file" | sha256sum -c - || die "$file: SHA-256 does not match tools/switch2/pins.sh"
    done
    dkp-pacman -U --noconfirm "$work/$LIBOUNCE_PKG" "$work/$OUNCEVK_PKG"
fi

step "2. SDL3 (sdl3-nx at ${SDL3NX_REV:0:12}) with tools/switch2/patches/sdl3-nx-switch2.patch"
dir=$work/sdl3-nx
[[ -d $dir/.git ]] || git -c core.autocrlf=false clone -q "$SDL3NX_URL" "$dir"
if [[ $(git -C "$dir" rev-parse HEAD) != "$SDL3NX_REV" ]]; then
    git -C "$dir" fetch -q origin
    git -C "$dir" -c advice.detachedHead=false checkout -q --force "$SDL3NX_REV"
fi
git -C "$dir" checkout -q --force .
git -C "$dir" clean -fdq
git -C "$dir" apply "$here/tools/switch2/patches/sdl3-nx-switch2.patch" || die "the SDL patch did not apply"
cmake -S "$dir" -B "$work/sdl-build" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$toolchain" -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$prefix" -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF \
    -DSDL_VULKAN=ON -DSDL_RENDER_VULKAN=OFF > "$work/sdl-configure.log" 2>&1 ||
    { tail -30 "$work/sdl-configure.log"; die "SDL configure"; }
ninja -C "$work/sdl-build" > "$work/sdl-build.log" 2>&1 ||
    { grep -E "error|FAILED" "$work/sdl-build.log" | head -30; die "SDL build"; }
ninja -C "$work/sdl-build" install > /dev/null
echo "SDL3 in $prefix"
