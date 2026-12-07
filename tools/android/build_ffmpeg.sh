#!/usr/bin/env bash
# FFmpeg for Android (movies and the game's music; docs/port/android.md):
# tools/build_ffmpeg.sh with the NDK's clang, one build per ABI the APK
# carries, into build/deps/ffmpeg-android-<arch>, where the Android build
# (CMake, through Gradle) finds it.
#
#   tools/android/build_ffmpeg.sh [arm64|x64]...   default: both
#
# On Windows from MSYS2's shell (make, and the NDK's Windows clang), on
# Linux or macOS from any shell. The NDK: ANDROID_NDK_HOME, else the
# version below in the SDK (ANDROID_HOME, else the SDK's default place).
#
# The host compiler FFmpeg's configure asks for is only tried, never run
# (no programs, no hardcoded tables): the NDK's x86_64 one will do.
# Position-independent code (the game is a shared library, libmain.so);
# the API level is the APK's minSdk. The emulator's x86_64 build has no
# x86 assembly: it would need nasm and text relocations in a shared library.
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)

NDK_VERSION=28.2.13676358
API=26 # android/app/build.gradle's minSdk

case "$(uname -s)" in
    MINGW* | MSYS* | CYGWIN*)
        host=windows-x86_64 exe=.exe
        sdk_default="$(cygpath -u "${LOCALAPPDATA:-C:/}")/Android/Sdk"
        ;;
    Darwin) host=darwin-x86_64 exe= sdk_default="$HOME/Library/Android/sdk" ;;
    *) host=linux-x86_64 exe= sdk_default="$HOME/Android/Sdk" ;;
esac
sdk=${ANDROID_HOME:-$sdk_default}
ndk=${ANDROID_NDK_HOME:-$sdk/ndk/$NDK_VERSION}
bin=$ndk/toolchains/llvm/prebuilt/$host/bin
[ -x "$bin/clang$exe" ] || { echo "no NDK clang in $bin (ANDROID_NDK_HOME?)" >&2; exit 1; }

abis=("$@")
[ ${#abis[@]} -gt 0 ] || abis=(arm64 x64)
for abi in "${abis[@]}"; do
    case "$abi" in
        arm64) triple=aarch64-linux-android ffarch=aarch64 asm="--enable-neon" ;;
        x64) triple=x86_64-linux-android ffarch=x86_64 asm="--disable-x86asm" ;;
        *) echo "unknown ABI $abi (arm64, x64)" >&2; exit 1 ;;
    esac
    # (the NDK's per-target clang scripts; bash ones on Windows too)
    export CC="$bin/$triple$API-clang"
    export AR="$bin/llvm-ar$exe" NM="$bin/llvm-nm$exe" RANLIB="$bin/llvm-ranlib$exe"
    export FFMPEG_CONFIGURE_EXTRA="--target-os=android --arch=$ffarch --enable-cross-compile --enable-pic \
$asm --enable-pthreads --host-cc=$bin/x86_64-linux-android$API-clang --strip=$bin/llvm-strip$exe"
    sh "$here/tools/build_ffmpeg.sh" "$here/build/deps/ffmpeg-android-$abi"
done
