#!/usr/bin/env bash
# FFmpeg for the Switch 2 (movies and the game's music; docs/port/switch2.md):
# tools/build_ffmpeg.sh with devkitA64, into build/deps/ffmpeg-switch2, where
# the Switch 2 build finds it. On Linux or WSL with devkitPro (DEVKITPRO set,
# or /opt/devkitpro) and libounce (tools/switch2/build_deps.sh); needs make.
#
# The Switch 2's CPU (Cortex-A78C) as libounce builds for it: soft TLS,
# position-independent (an NRO is relocated where it is loaded).
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
export CC=aarch64-none-elf-gcc AR=aarch64-none-elf-ar NM=aarch64-none-elf-nm RANLIB=aarch64-none-elf-ranlib
flags="-D__SWITCH__ -D__SWITCH2__ -mcpu=cortex-a78c+crypto -mtp=soft -fPIE -ftls-model=local-exec \
-ffunction-sections -fdata-sections -I$DEVKITPRO/libounce/include"
extra="--target-os=none --arch=aarch64 --cpu=cortex-a78c --enable-cross-compile --enable-neon \
--disable-runtime-cpudetect --enable-pthreads --host-cc=gcc"
for f in $flags; do extra="$extra --extra-cflags=$f"; done
export FFMPEG_CONFIGURE_EXTRA=$extra
exec sh "$here/tools/build_ffmpeg.sh" "${1:-$here/build/deps/ffmpeg-switch2}"
