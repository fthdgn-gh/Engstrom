#!/usr/bin/env bash
# The results of a configure's feature checks (SDL's and zlib's "Looking
# for ...", "Performing Test ..."), from its CMakeCache.txt, as an initial
# cache for the next configure (cmake -C): the checks a result is given for
# are not run again. CI keeps the file between runs for as long as the
# runner's image, the toolchain and the CMake files are the same
# (.github/workflows/desktop.yml); a configure runs them all in about a
# minute on Windows, where starting a process is slow.
#
#   ci_cmake_checks.sh BUILD/CMakeCache.txt > checks.cmake
#
# Only the check modules' results: internal entries named as they name them.
set -euo pipefail
cache=${1:?usage: ci_cmake_checks.sh CMakeCache.txt}
grep -E '^(HAVE_|LIBC_|COMPILER_SUPPORTS_|LINKER_SUPPORTS_|CMAKE_HAVE_|Z_HAVE_|OFF64_T)[A-Za-z0-9_]*:INTERNAL=' "$cache" |
    sed -E 's/\\/\\\\/g; s/"/\\"/g; s/^([A-Za-z0-9_]+):INTERNAL=(.*)$/set(\1 "\2" CACHE INTERNAL "")/'
