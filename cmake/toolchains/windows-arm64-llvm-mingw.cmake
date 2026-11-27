# Cross-building Engstrom for Windows on ARM64 with llvm-mingw
# (https://github.com/mstorsjo/llvm-mingw; docs/port/building.md, "ARM64"),
# from Windows or Linux. Its bin folder on PATH:
#
#   cmake -S . -B build-arm64 -G Ninja -DCMAKE_BUILD_TYPE=Release \
#         -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/windows-arm64-llvm-mingw.cmake \
#         -DENGSTROM_FFMPEG_DIR=<an FFmpeg built for aarch64 by tools/build_ffmpeg.sh>

set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR ARM64)

set(CMAKE_C_COMPILER aarch64-w64-mingw32-clang)
set(CMAKE_CXX_COMPILER aarch64-w64-mingw32-clang++)
set(CMAKE_RC_COMPILER aarch64-w64-mingw32-windres)
