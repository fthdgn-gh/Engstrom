#!/usr/bin/env bash
# Engstrom for the PS5 (homebrew): the console's dependencies, then the game
# as a title folder (docs/port/ps5.md). On Linux or WSL:
#
#   tools/ps5/build.sh             the title in build/ps5-release/dist/PPSA98371
#   tools/ps5/build.sh --prepare   only the sources and SDL's patches (no host packages needed)
#
# Steps (each logged; the first failure stops the build):
#   1. host check (prints the apt line when something is missing)
#   2. the pinned repositories into $ENGSTROM_PS5_DEPS (default ~/engstrom-ps5-deps)
#   3. PS5_Vulkan: its payload SDK pin, the native tool, libc.prx, RADV (release; a long build)
#   4. PS5_DevilutionX: its payload SDK pin for titles, SDL 3.4.10 with its PS5 patch,
#      SDL_gpu's conformance check compiled out on the PS5 (tools/ps5/patch_sdl_conformance.py)
#   5. Engstrom with the payload SDK's toolchain into build/ps5-release, linked into the title
#
# The dependencies are built once and reused; delete $ENGSTROM_PS5_DEPS to start over.
# ENGSTROM_PS5_BUILD: another build folder; ENGSTROM_PS5_CMAKE_ARGS: more CMake options
# (a diagnostic build: ENGSTROM_PS5_BUILD=build/ps5-logs ENGSTROM_PS5_CMAKE_ARGS=-DENGSTROM_LOGS=ON).
#
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail

here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd) # the repository
# shellcheck source=tools/ps5/pins.sh
source "$here/tools/ps5/pins.sh"
work=${ENGSTROM_PS5_DEPS:-$HOME/engstrom-ps5-deps}
build=${ENGSTROM_PS5_BUILD:-$here/build/ps5-release}
build=$(realpath -m -- "$build") # whole: the link runs inside the build folder
dist=$build/dist
step() { printf '\n==> %s\n' "$*"; }
die() { printf 'BUILD STOPPED: %s\n' "$*" >&2; exit 1; }

prepare_only=false
[[ ${1:-} == --prepare ]] && prepare_only=true

step "1. host"
if $prepare_only; then
    echo "skipped (--prepare)"
else
apt_line="sudo apt install clang lld llvm llvm-dev libclang-dev libclang-cpp21-dev libclang-rt-21-dev libclc-21 libclc-21-dev libllvmspirvlib-21-dev llvm-spirv-21 spirv-tools spirv-tools-dev meson bison flex python3-mako glslang-tools unzip zstd bsdextrautils"
missing=()
for command in git cmake ninja meson make python3 wget unzip flock sha256sum rsync clang clang++ ld.lld llvm-ar llvm-nm llvm-config bison flex pkg-config glslangValidator rev; do
    command -v "$command" > /dev/null || missing+=("$command")
done
python3 -c 'import mako' 2> /dev/null || missing+=("python3-mako")
for module in libclc LLVMSPIRVLib SPIRV-Tools; do
    pkg-config --exists "$module" 2> /dev/null || missing+=("pkg-config:$module")
done
[[ -e $(clang --print-resource-dir 2> /dev/null)/lib/linux/libclang_rt.builtins-x86_64.a ]] ||
    missing+=("libclang_rt.builtins-x86_64.a")
[[ -f /usr/lib/clc/spirv64-mesa3d-.spv ]] || missing+=("/usr/lib/clc/spirv64-mesa3d-.spv (libclc-21)")
if (( ${#missing[@]} )); then
    echo "missing: ${missing[*]}"
    echo "install them with:"
    echo "    $apt_line"
    die "host packages missing"
fi
echo "clang $(clang --version | head -1), meson $(meson --version), cmake $(cmake --version | head -1)"
fi

step "2. sources into $work"
mkdir -p "$work"
fetch() { # url dir revision
    local url=$1 dir=$work/$2 rev=$3
    [[ -d $dir/.git ]] || git clone -q "$url" "$dir"
    git -C "$dir" cat-file -e "$rev^{commit}" 2> /dev/null || git -C "$dir" fetch -q origin
    git -C "$dir" cat-file -e "$rev^{commit}" || die "$2 has no commit $rev"
}
fetch "$PS5_VULKAN_URL" PS5_Vulkan "$PS5_VULKAN_REV"
# Mesa (1 GiB) only when RADV is not built yet at its pin (CI keeps the built
# RADV and not Mesa; PS5_Vulkan's tools/build-radv.sh checks the same file).
radv_provenance=$work/PS5_Vulkan/.deps/native/radv-release/PROVENANCE.txt
if [[ -f $radv_provenance ]] && grep -q "^revision: $PS5_MESA_REV$" "$radv_provenance"; then
    echo "RADV is built at $PS5_MESA_REV: Mesa's source not needed"
else
    fetch "$PS5_MESA_URL" PS5_Mesa "$PS5_MESA_REV"
fi
fetch "$PS5_PAYLOAD_SDK_URL" PS5_PayloadSDK "$PS5_SDK_REV_TITLE"
git -C "$work/PS5_PayloadSDK" cat-file -e "$PS5_SDK_REV_RADV^{commit}" || die "PS5_PayloadSDK has no $PS5_SDK_REV_RADV"
fetch "$PS5_DEVILUTIONX_URL" PS5_DevilutionX "$PS5_DEVILUTIONX_REV"
git -C "$work/PS5_Vulkan" checkout -q --detach "$PS5_VULKAN_REV"
git -C "$work/PS5_DevilutionX" checkout -q --detach "$PS5_DEVILUTIONX_REV"
vulkan=$work/PS5_Vulkan
dx=$work/PS5_DevilutionX
# the pins this repository records must be the ones those scripts use
[[ $(sed -n 's/^mesa_revision=\${PS5_MESA_REVISION:-\(.*\)}$/\1/p' "$vulkan/tools/build-radv.sh") == "$PS5_MESA_REV" ]] ||
    die "PS5_Vulkan's tools/build-radv.sh pins another Mesa revision than tools/ps5/pins.sh"
[[ $(sed -n 's/^sdk_revision=//p' "$vulkan/tools/setup-native-dependencies.sh") == "$PS5_SDK_REV_RADV" ]] ||
    die "PS5_Vulkan's SDK pin differs from tools/ps5/pins.sh"
[[ $(sed -n 's/^sdk_revision=//p' "$dx/ps5/tools/setup-sdk.sh") == "$PS5_SDK_REV_TITLE" ]] ||
    die "PS5_DevilutionX's SDK pin differs from tools/ps5/pins.sh"
grep -q "^tag=$SDL_TAG$" "$dx/ps5/tools/setup-sdl.sh" || die "PS5_DevilutionX's SDL tag differs from tools/ps5/pins.sh"
echo "PS5_Vulkan $PS5_VULKAN_REV, PS5_Mesa $PS5_MESA_REV, PS5_DevilutionX $PS5_DEVILUTIONX_REV"
if $prepare_only; then
    step "SDL $SDL_TAG with PS5_DevilutionX's patch"
    sdl=$(bash "$dx/ps5/tools/setup-sdl.sh") || die "PS5_DevilutionX setup-sdl.sh"
    [[ $(git -C "$sdl" rev-parse HEAD) == "$SDL_REV" ]] || die "SDL is not at $SDL_REV"
    git -C "$sdl" diff --stat | tail -1
    step "prepared (--prepare): run without it once the host packages are installed"
    exit 0
fi

step "3a. PS5_Vulkan: payload SDK ${PS5_SDK_REV_RADV:0:12} and zlib"
(cd "$vulkan" && bash tools/setup-native-dependencies.sh) || die "PS5_Vulkan tools/setup-native-dependencies.sh"

step "3b. PS5_Vulkan: libc.prx (tools/rebuild-libc.sh, checksum-verified) and the native tool"
if ! (cd "$vulkan/runtime" && sha256sum --check --strict --quiet libc.prx.sha256 2> /dev/null); then
    (cd "$vulkan" && bash tools/rebuild-libc.sh) || die "PS5_Vulkan tools/rebuild-libc.sh"
fi
if [[ ! -x $vulkan/build/host/ps5-native-tool ]]; then
    # the command PS5_Vulkan's tools/build.sh builds it with
    zlib_root=$vulkan/.deps/native/zlib/root
    native=$vulkan/tooling/native
    mkdir -p "$vulkan/build/host"
    clang++ -std=c++20 -O2 -Wall -Wextra -Werror -I "$zlib_root/usr/include" \
        "$native/native_app_builder.cpp" "$native/self_container.cpp" "$native/elf_object.cpp" \
        "$native/sce_module_writer.cpp" "$(find "$zlib_root" -type f -name libz.a -print -quit)" \
        -o "$vulkan/build/host/ps5-native-tool" || die "building ps5-native-tool"
fi

step "3c. PS5_Vulkan: RADV release archive at ${PS5_MESA_REV:0:12} (a long build; logs in $vulkan/.deps/work/)"
(cd "$vulkan" && PS5_MESA_FORK="$work/PS5_Mesa" bash tools/build-radv.sh release) ||
    die "PS5_Vulkan tools/build-radv.sh release (see $vulkan/.deps/work/radv-build-ps5-release.log and radv-clc-build.log)"
cat "$vulkan/.deps/native/radv-release/PROVENANCE.txt"

step "4. PS5_DevilutionX: payload SDK ${PS5_SDK_REV_TITLE:0:12} for the title, SDL $SDL_TAG with its PS5 patch"
sdk=$(PS5_PAYLOAD_SDK_FORK="$work/PS5_PayloadSDK" bash "$dx/ps5/tools/setup-sdk.sh") || die "PS5_DevilutionX setup-sdk.sh"
sdl=$(bash "$dx/ps5/tools/setup-sdl.sh") || die "PS5_DevilutionX setup-sdl.sh"
[[ $(git -C "$sdl" rev-parse HEAD) == "$SDL_REV" ]] || die "SDL is not at $SDL_REV"
# SDL_gpu skips non-conformant Vulkan drivers, the PS5's RADV among them.
python3 "$here/tools/ps5/patch_sdl_conformance.py" "$sdl/src/gpu/vulkan/SDL_gpu_vulkan.c" ||
    die "tools/ps5/patch_sdl_conformance.py"
echo "SDK $sdk, SDL $sdl"

step "4b. FFmpeg for the PS5 (tools/build_ffmpeg.sh with the payload SDK's compiler; once)"
if [[ ! -f $here/build/deps/ffmpeg-ps5/lib/libavcodec.a ]]; then
    CC="$sdk/bin/prospero-clang" AR="$sdk/bin/prospero-ar" NM="$sdk/bin/prospero-nm" RANLIB="$sdk/bin/prospero-ranlib" \
        FFMPEG_CONFIGURE_EXTRA="--target-os=freebsd --arch=x86_64 --enable-cross-compile --enable-pic --host-cc=clang" \
        sh "$here/tools/build_ffmpeg.sh" > "$work/ffmpeg-ps5.log" 2>&1 ||
        { tail -30 "$work/ffmpeg-ps5.log" || true; die "tools/build_ffmpeg.sh (log: $work/ffmpeg-ps5.log)"; }
fi
echo "FFmpeg: $here/build/deps/ffmpeg-ps5"

step "4c. the graft loader helper (tools/ps5/graft), embedded in the eboot"
graft_title=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["titleId"])' "$here/cmake/ps5/sce_sys/param.json")
rm -f "$here/tools/ps5/graft/engstrom-graft.elf"
make -C "$here/tools/ps5/graft" PS5_PAYLOAD_SDK="$sdk" TITLE_ID="$graft_title" || die "building the graft helper"
python3 "$here/tools/ps5/embed_payload.py" "$here/tools/ps5/graft/engstrom-graft.elf" \
    "$here/src/apps/engstrom/graft_payload_ps5.h" || die "embedding the graft helper"
echo "graft helper embedded ($(stat -c%s "$here/tools/ps5/graft/engstrom-graft.elf") bytes)"

step "5. Engstrom (the payload SDK's toolchain, SDL3 with SDL_GPU on, RADV) into $build"
export PS5_CLANG=${PS5_CLANG:-$(command -v clang)}
export PS5_DIST_DIR=$dist
export SDL_LICENSE=$sdl/LICENSE.txt
# Configured every time (cheap): it picks up FFmpeg once built.
mkdir -p "$build"
cmake -S "$here" -B "$build" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$sdk/toolchain/prospero.cmake" \
    -DCMAKE_BUILD_TYPE=Release -DENGSTROM_PS5_SDL_DIR="$sdl" -DPS5_VULKAN_DIR="$vulkan" \
    -DPS5_DEVILUTIONX_DIR="$dx" -DPS5_PAYLOAD_SDK="$sdk" ${ENGSTROM_PS5_CMAKE_ARGS:-} > "$build/configure.log" 2>&1 ||
    { tail -40 "$build/configure.log" || true; die "cmake configure (log: $build/configure.log)"; }
grep -i "ffmpeg\|movies" "$build/configure.log" | head -2 || true
config=$(find "$build/sdl" -name SDL_build_config.h -path '*build_config*' | head -1)
for define in SDL_VIDEO_DRIVER_PS5 SDL_VIDEO_VULKAN SDL_GPU_VULKAN SDL_JOYSTICK_PS5; do
    grep -q "^#define $define 1" "$config" || die "$define is not on in $config"
done
ninja -C "$build" engstrom > "$build/build.log" 2>&1 ||
    { { grep -E 'error|FAILED|missing|refuse' "$build/build.log" || true; } | head -40; die "build (log: $build/build.log)"; }
tail -1 "$build/build.log"

title_id=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["titleId"])' "$here/cmake/ps5/sce_sys/param.json")
app=$dist/$title_id
[[ -f $app/eboot.bin ]] || die "no $app/eboot.bin after the link"

{
    echo "Engstrom PS5 build, $(date -u '+%Y-%m-%d %H:%M UTC')"
    echo "Engstrom $(git -C "$here" rev-parse HEAD 2> /dev/null || echo 'not committed')$(git -C "$here" diff --quiet 2> /dev/null || echo ' (with local changes)')"
    echo "PS5_Vulkan $PS5_VULKAN_REV"
    echo "PS5_Mesa (RADV) $PS5_MESA_REV"
    echo "PS5_PayloadSDK $PS5_SDK_REV_RADV (RADV), $PS5_SDK_REV_TITLE (title)"
    echo "PS5_DevilutionX $PS5_DEVILUTIONX_REV"
    echo "SDL $SDL_TAG $SDL_REV + PS5_DevilutionX ps5/patches/sdl.patch + tools/ps5/patch_sdl_conformance.py, SDL_GPU on"
    echo "host clang: $(clang --version | head -1)"
    echo "eboot.bin sha256 $(sha256sum "$app/eboot.bin" | cut -d' ' -f1)"
} > "$app/BUILD-INFO.txt"
cat "$app/BUILD-INFO.txt"
# The title zipped too (its folder inside), to copy or hand over in one piece.
(cd "$dist" && rm -f "$title_id.zip" && python3 -m zipfile -c "$title_id.zip" "$title_id/")
step "done: $app (and $dist/$title_id.zip)"
