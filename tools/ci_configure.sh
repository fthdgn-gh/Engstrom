#!/usr/bin/env bash
# CI's configure of a desktop preset (.github/workflows/desktop.yml):
#
#   ci_configure.sh PRESET
#
# - Compiles go through ccache, set as the build's launcher (a cache entry)
#   and not the environment's CMAKE_<LANG>_COMPILER_LAUNCHER, which every
#   feature check's throwaway project would read too: each check built in a
#   folder of a new name, ccache missed them all.
# - No precompiled headers (SDL's SDL_internal.h): ccache cannot cache a
#   compile that uses one, so SDL's sources were compiled every run.
# - The feature checks' results (tools/ci_cmake_checks.sh) from
#   build/cmake-checks-<target>.cmake (the preset less -release: both builds
#   of a target share them) when CI kept it or an earlier configure of the
#   job wrote it; written after the first configure without one.
set -euo pipefail
preset=${1:?usage: ci_configure.sh PRESET}
checks=build/cmake-checks-${preset%-release}.cmake
args=(--preset "$preset"
    -DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache
    -DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON)
if [[ -f $checks ]]; then
    echo "feature check results from $checks"
    args+=(-C "$checks")
fi
cmake "${args[@]}"
if [[ ! -f $checks ]]; then
    bash "$(dirname -- "${BASH_SOURCE[0]}")/ci_cmake_checks.sh" "build/$preset/CMakeCache.txt" > "$checks"
fi
