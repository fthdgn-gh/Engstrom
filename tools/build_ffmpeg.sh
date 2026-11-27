#!/bin/sh
# Builds the small static FFmpeg the port plays movies with
# (docs/port/frontend.md, "Movies"): only the decoders and containers it
# needs, no programs, no network, nothing found on the system by chance.
#
#   Bink 1 (the game's movies) .bik
#   WebM / Matroska: VP8, VP9 video; Opus, Vorbis audio (for mods)
#   Ogg: Theora video; Vorbis, Opus audio (for mods)
#   ASF: WMA 2 audio (the game's music and speech banks, <bank>.dsb)
#
# Usage (a POSIX shell with make and nasm: MSYS2 on Windows):
#   tools/build_ffmpeg.sh [install-dir]          default: build/ffmpeg
# Toolchain: CC, AR, NM, RANLIB from the environment; FFMPEG_CONFIGURE_EXTRA
# for cross builds (e.g. --target-os=mingw32 --arch=x86_64 --enable-cross-compile).
# CMake finds the result with -DENGSTROM_FFMPEG_DIR=<install-dir>.
#
# FFmpeg is LGPL 2.1 or later; built this way (no GPL parts enabled) it can
# be linked by the port (GPL 3 or later).
set -e

VERSION=7.1.1
SHA256=733984395e0dbbe5c046abda2dc49a5544e7e0e1e2366bba849222ae9e3a03b1
ROOT=$(cd "$(dirname "$0")/.." && pwd)
PREFIX=${1:-$ROOT/build/ffmpeg}
WORK=$ROOT/build/_deps/ffmpeg
SRC=$WORK/ffmpeg-$VERSION

mkdir -p "$WORK"
if [ ! -d "$SRC" ]; then
    curl -fL -o "$WORK/ffmpeg-$VERSION.tar.xz" "https://ffmpeg.org/releases/ffmpeg-$VERSION.tar.xz"
    echo "$SHA256  $WORK/ffmpeg-$VERSION.tar.xz" | sha256sum -c - || { rm -f "$WORK/ffmpeg-$VERSION.tar.xz"; exit 1; }
    tar -C "$WORK" -xJf "$WORK/ffmpeg-$VERSION.tar.xz"
fi

BUILD=$WORK/build
rm -rf "$BUILD"
mkdir -p "$BUILD"
cd "$BUILD"

"$SRC/configure" \
    --prefix="$PREFIX" \
    --enable-static --disable-shared \
    --disable-programs --disable-doc --disable-network --disable-autodetect \
    --disable-everything \
    --disable-avdevice --disable-avfilter \
    --enable-avcodec --enable-avformat --enable-avutil --enable-swscale --enable-swresample \
    --enable-decoder=bink,binkaudio_rdft,binkaudio_dct,vp8,vp9,theora,vorbis,opus,wmav2 \
    --enable-demuxer=bink,matroska,ogg,asf \
    --enable-parser=vp8,vp9,vorbis,opus \
    --enable-protocol=file \
    --cc="${CC:-cc}" --ar="${AR:-ar}" --nm="${NM:-nm}" --ranlib="${RANLIB:-ranlib}" \
    $FFMPEG_CONFIGURE_EXTRA

make -j"$(nproc 2>/dev/null || echo 4)"
make install
echo "FFmpeg $VERSION installed in $PREFIX"
