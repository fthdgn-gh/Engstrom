#!/usr/bin/env bash
# FFmpeg for the PS Vita (movies and the game's music; docs/port/vita.md):
# tools/build_ffmpeg.sh with VitaSDK's compiler, into build/deps/ffmpeg-vita,
# where the Vita build finds it. On Linux or WSL with VitaSDK (VITASDK set,
# or ~/vitasdk); needs make (and FFmpeg's configure: a POSIX shell).
#
# Cortex-A9 with NEON. No threads: newlib's pthreads need the whole-archive
# link the app does, and the decoders used (Bink, WMA 2) decode one frame at
# a time anyway.
#
# Enums as ints (-fno-short-enums): VitaSDK's compiler makes them as small as
# their values allow, but FFmpeg's option tables write enum fields as ints
# (and pass enum pointers as int pointers, an error to GCC 14 and later).
# The one Engstrom file that includes FFmpeg is built the same way
# (src/video/CMakeLists.txt), so both agree on FFmpeg's structs. gnu17: GCC
# 15's default is C23.
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
export VITASDK=${VITASDK:-$HOME/vitasdk}
export PATH=$VITASDK/bin:$PATH
export CC=arm-vita-eabi-gcc AR=arm-vita-eabi-ar NM=arm-vita-eabi-nm RANLIB=arm-vita-eabi-ranlib
export FFMPEG_CONFIGURE_EXTRA="--target-os=none --arch=arm --cpu=cortex-a9 --enable-cross-compile --enable-neon \
--disable-pthreads --disable-w32threads --disable-os2threads --host-cc=gcc \
--extra-cflags=-mfpu=neon --extra-cflags=-mfloat-abi=hard --extra-cflags=-fno-short-enums --extra-cflags=-std=gnu17"
# patches/ffmpeg-small-fft-tables.patch: FFmpeg's transforms keep static
# tables up to 2^21 points, ~18 MiB of .bss the Vita allocates whole at
# start (a desktop maps it only when touched); the game's decoders (Bink
# audio, WMA 2) use a few thousand points. Up to 2^16 kept.
export FFMPEG_PATCHES="$here/tools/vita/patches/ffmpeg-small-fft-tables.patch"
exec sh "$here/tools/build_ffmpeg.sh" "$@"
