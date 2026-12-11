#!/usr/bin/env bash
# The PS5 title folder (tools/ps5/build.sh) as a debug package, an FPKG the console's
# package installer takes (docs/port/ps5.md, "The package"). On Linux or WSL:
#
#   tools/ps5/make_pkg.sh          build/ps5-release/dist/PPSA98371 -> build/ps5-release/pkg/engstrom-ps5.pkg
#
# The package is made by Alembic's command-line tool, built from its repository at the
# revision pinned below (into $ENGSTROM_PS5_DEPS, on the first run; ALEMBIC_CLI names
# one already built instead). The key files a debug package is made with are never in
# this repository: they are fetched at pinned commits of the projects that publish them
# and checked by their SHA-256, as Alembic's own CI does for its app's package:
# ProsperoPkgTool's public moduli, LibOrbisPkg's Keys.cs (a debug licence: without one
# the title shows a lock) and LibProsperoPKG's Keys.cs (the keystone, which a homebrew
# title has none of). The outer seed comes from eboot.bin's digest, so one build always
# packs to the same bytes.
#
# ENGSTROM_PS5_BUILD: the build folder, as for tools/ps5/build.sh.
#
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail

here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd) # the repository
# fthdgn-gh/Alembic v0.8.2. Pinned here, not in pins.sh, whose digest keys CI's
# dependency cache.
ALEMBIC_URL=https://github.com/fthdgn-gh/Alembic.git
ALEMBIC_REV=3cca8f8ae3a589149e81ed3b60b3c6f6f0a3c222
work=${ENGSTROM_PS5_DEPS:-$HOME/engstrom-ps5-deps}
build=${ENGSTROM_PS5_BUILD:-$here/build/ps5-release}
build=$(realpath -m -- "$build") # whole: the link runs inside the build folder
step() { printf '\n==> %s\n' "$*"; }
die() { printf 'PACKAGE STOPPED: %s\n' "$*" >&2; exit 1; }

title_id=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["titleId"])' "$here/cmake/ps5/sce_sys/param.json")
app=$build/dist/$title_id
[[ -f $app/eboot.bin ]] || die "no $app/eboot.bin: run tools/ps5/build.sh first"

step "1. Alembic's command-line tool"
cli=${ALEMBIC_CLI:-}
if [[ -z $cli ]]; then
    src=$work/Alembic
    if [[ ! -d $src/.git ]]; then
        mkdir -p "$work"
        git clone --quiet "$ALEMBIC_URL" "$src"
    fi
    if [[ $(git -C "$src" rev-parse HEAD) != "$ALEMBIC_REV" ]]; then
        git -C "$src" fetch --quiet origin
        git -C "$src" checkout --quiet --force "$ALEMBIC_REV"
    fi
    [[ $(git -C "$src" rev-parse HEAD) == "$ALEMBIC_REV" ]] || die "Alembic is not at $ALEMBIC_REV"
    cli=$work/alembic-build/alembic
    if [[ ! -x $cli || $(cat "$work/alembic-build/engstrom-rev" 2> /dev/null) != "$ALEMBIC_REV" ]]; then
        # With GCC: its sources do not build with clang 21 on GCC 15's standard library. The
        # bundled zlib, so that no zlib development package is needed.
        cmake -S "$src" -B "$work/alembic-build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
            -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ -DALEMBIC_BUILD_ENGINE=OFF -DALEMBIC_BUILD_TESTS=OFF -DALEMBIC_BUNDLED_ZLIB=ON > "$work/alembic-configure.log" 2>&1 ||
            { tail -20 "$work/alembic-configure.log"; die "configuring Alembic (log: $work/alembic-configure.log)"; }
        ninja -C "$work/alembic-build" alembic > "$work/alembic-build.log" 2>&1 ||
            { grep -E 'error|FAILED' "$work/alembic-build.log" | head -20; die "building Alembic (log: $work/alembic-build.log)"; }
        echo "$ALEMBIC_REV" > "$work/alembic-build/engstrom-rev"
    fi
fi
[[ -x $cli ]] || die "no Alembic command-line tool at $cli"
echo "$cli"

step "2. the key files (pinned, checked)"
keys=$work/package-keys
mkdir -p "$keys/fpkg"
fetch() { # url, file, sha256
    if [[ ! -f $2 ]] || ! echo "$3  $2" | sha256sum -c --status -; then
        curl -sfL --retry 3 -o "$2" "$1" || die "downloading $1"
    fi
    echo "$3  $2" | sha256sum -c --quiet - || die "$2 is not the expected file"
}
ppt=https://raw.githubusercontent.com/pearlxcore/ProsperoPkgTool/f2c91cd7a5d8440b7b9ae5e0b1154334093bf613/ProsperoPkgTool/Keys
fetch "$ppt/passcode.bin" "$keys/fpkg/passcode.bin" 81e8283d582f522d8da34565ecd6ab39a38b3d3c0cacef078df97d2b285ec24e
fetch "$ppt/mount_image.bin" "$keys/fpkg/mount_image.bin" 4510462812321cea26b4c0155e363955b16e31b89252b92510accad02eca5cd0
fetch "$ppt/metadata_modulus.bin" "$keys/fpkg/metadata_modulus.bin" 4a585ee47fea88d6b121d5e8afc9829438a27ee325cebec56a2ff537129a37c5
fetch https://raw.githubusercontent.com/maxton/LibOrbisPkg/643477263b2644e0803e0f58b8726ea4e3f3b7d4/LibOrbisPkg/Util/Keys.cs \
    "$keys/LibOrbisPkg-Keys.cs" 48b44dd03e653a5c0991b0a2975477802ea2639c4e6ea3270b2ff20a1856f8a7
fetch https://raw.githubusercontent.com/SvenGDK/LibProsperoPKG/748eabf1b7d17819528cabf367d8e27109d8fce3/src/LibProsperoPkg/Util/Keys.cs \
    "$keys/LibProsperoPKG-Keys.cs" b22c0e64bf2269371c0e867145bd0103ca46b36102717c61789b95680991db10
echo "ok"

step "3. the package"
# eboot.bin and libc.prx are fake-signed already and go in as they are.
out=$build/pkg
mkdir -p "$out"
seed=$(sha256sum "$app/eboot.bin" | cut -c1-32)
"$cli" convert "$app" "$out/engstrom-ps5.pkg" --overwrite --seed "$seed" --keys "$keys/fpkg" \
    --ps4-keys "$keys/LibOrbisPkg-Keys.cs" --keystone-keys "$keys/LibProsperoPKG-Keys.cs" ||
    die "alembic convert"
"$cli" ls "$out/engstrom-ps5.pkg" > /dev/null || die "the package does not read back"
echo "done: $out/engstrom-ps5.pkg ($(wc -c < "$out/engstrom-ps5.pkg") bytes)"
