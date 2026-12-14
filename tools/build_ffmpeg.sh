#!/bin/sh
# Builds the small static FFmpeg the port plays movies with
# (docs/port/frontend.md, "Movies"): only the decoders and containers it
# needs, no programs, no network, nothing found on the system by chance.
#
#   Bink 1 (the game's movies) .bik
#   ASF: WMA 2 audio (the game's music and speech banks, <bank>.dsb)
# and for mods:
#   WebM / Matroska (.webm .mkv): VP8, VP9, H.264, H.265, MPEG-4 video
#   MP4 / QuickTime (.mp4 .m4v .mov .m4a): H.264, H.265, MPEG-4 video; AAC, ALAC, MP3 audio
#   Ogg (.ogg .ogv .opus): Theora video; Vorbis, Opus, FLAC audio
#   MP3, FLAC, WAV (PCM), raw AAC (.aac) audio files
# (AV1 is not in: FFmpeg's own AV1 decoder needs hardware; it would take
# the dav1d library.)
#
# Usage (a POSIX shell with make and nasm: MSYS2 on Windows):
#   tools/build_ffmpeg.sh [install-dir]   default: build/deps/ffmpeg-<target>
# Toolchain: CC, AR, NM, RANLIB from the environment; FFMPEG_CONFIGURE_EXTRA
# for cross builds (e.g. --target-os=mingw32 --arch=x86_64 --enable-cross-compile;
# the PS Vita's: tools/vita/build_ffmpeg.sh; Android's: tools/android/build_ffmpeg.sh;
# an Intel Mac build on Apple silicon: CC="cc -arch x86_64" with
# --arch=x86_64 --enable-cross-compile; iOS: CC="xcrun -sdk iphoneos clang
# -target arm64-apple-ios15.0" with --target-os=darwin --arch=aarch64
# --enable-cross-compile).
# FFMPEG_PATCHES: patch files for the target (the Vita's).
# CMake finds the default install dir by itself (the target's, as above);
# another with -DENGSTROM_FFMPEG_DIR=<install-dir>.
#
# FFmpeg is LGPL 2.1 or later; built this way (no GPL parts enabled) it can
# be linked by the port (GPL 3 or later).
set -e

VERSION=7.1.1
SHA256=733984395e0dbbe5c046abda2dc49a5544e7e0e1e2366bba849222ae9e3a03b1
ROOT=$(cd "$(dirname "$0")/.." && pwd)

# The target, as the build folders name it (<platform>-<arch>), from the
# compiler: windows-x64, windows-arm64, linux-x64, linux-arm64, macos-arm64...
# (unquoted: CC may carry flags, e.g. "cc -arch x86_64")
machine=$(${CC:-cc} -dumpmachine)
case "$machine" in
    x86_64-* | amd64-*) arch=x64 ;;
    aarch64-* | arm64-*) arch=arm64 ;;
    *) arch=${machine%%-*} ;;
esac
case "$machine" in
    *ps5* | *prospero*) platform=ps5 ;;
    *vita*) platform=vita ;;
    *android*) platform=android ;;
    *-ios*) platform=ios ;;
    *mingw* | *windows*) platform=windows ;;
    *apple* | *darwin*) platform=macos ;;
    *linux*) platform=linux ;;
    *) platform=unknown ;;
esac
TARGET=$platform-$arch
[ "$platform" = ps5 ] && TARGET=ps5 # one CPU: the target is the console
[ "$platform" = vita ] && TARGET=vita
# macOS: built for the port's oldest macOS (CMakePresets.json), not the
# runner's, or every FFmpeg object makes the linker warn.
[ "$platform" = macos ] && export MACOSX_DEPLOYMENT_TARGET="${MACOSX_DEPLOYMENT_TARGET:-11.0}"

PREFIX=${1:-$ROOT/build/deps/ffmpeg-$TARGET}
WORK=$ROOT/build/deps/ffmpeg-src
SRC=$WORK/ffmpeg-$VERSION
echo "FFmpeg $VERSION for $TARGET into $PREFIX"

mkdir -p "$WORK"
if [ ! -d "$SRC" ]; then
    curl -fL -o "$WORK/ffmpeg-$VERSION.tar.xz" "https://ffmpeg.org/releases/ffmpeg-$VERSION.tar.xz"
    # sha256sum (GNU), else shasum (macOS).
    if command -v sha256sum >/dev/null 2>&1; then sum="sha256sum"; else sum="shasum -a 256"; fi
    echo "$SHA256  $WORK/ffmpeg-$VERSION.tar.xz" | $sum -c - || { rm -f "$WORK/ffmpeg-$VERSION.tar.xz"; exit 1; }
    tar -C "$WORK" -xJf "$WORK/ffmpeg-$VERSION.tar.xz"
fi
# FFMPEG_PATCHES (patch files, -p1): applied to a copy of the source of the
# target's own, the shared one left as released.
if [ -n "$FFMPEG_PATCHES" ]; then
    rm -rf "$WORK/ffmpeg-$VERSION-$TARGET"
    cp -R "$SRC" "$WORK/ffmpeg-$VERSION-$TARGET"
    SRC=$WORK/ffmpeg-$VERSION-$TARGET
    for p in $FFMPEG_PATCHES; do
        echo "patch: $p"
        patch -d "$SRC" -p1 < "$p"
    done
fi

BUILD=$ROOT/build/deps/ffmpeg-build-$TARGET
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
    --enable-decoder=bink,binkaudio_rdft,binkaudio_dct,wmav2 \
    --enable-decoder=vp8,vp9,theora,h264,hevc,mpeg4 \
    --enable-decoder=vorbis,opus,aac,mp3,mp3float,flac,alac \
    --enable-decoder=pcm_s16le,pcm_s16be,pcm_s24le,pcm_s32le,pcm_f32le,pcm_u8 \
    --enable-demuxer=bink,asf,matroska,ogg,mov,mp3,flac,wav,aac \
    --enable-parser=vp8,vp9,vorbis,opus,h264,hevc,mpeg4video,aac,mpegaudio,flac \
    --enable-protocol=file \
    --cc="${CC:-cc}" --ar="${AR:-ar}" --nm="${NM:-nm}" --ranlib="${RANLIB:-ranlib}" \
    $FFMPEG_CONFIGURE_EXTRA

make -j"$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)"
make install
echo "FFmpeg $VERSION installed in $PREFIX"
