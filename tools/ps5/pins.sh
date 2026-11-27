# The exact revisions the PS5 build uses (sourced by tools/ps5/build.sh; docs/port/ps5.md).
# SPDX-License-Identifier: GPL-3.0-or-later

# mihawk-99/PS5_Vulkan: RADV link recipe, CRT, native tool (ELF -> fake SELF), libc.prx (2026-11-10)
PS5_VULKAN_URL=https://github.com/mihawk-99/PS5_Vulkan.git
PS5_VULKAN_REV=7f492b4c6f67a4e8c8c67a4272cfeef22abea9cc
# mihawk-99/PS5_Mesa: RADV with the PS5 winsys. The revision is PS5_Vulkan's own pin
# (tools/build-radv.sh, mesa_revision), checked below (2026-10-12)
PS5_MESA_URL=https://github.com/mihawk-99/PS5_Mesa.git
PS5_MESA_REV=1ba9874f478657ccf6da72ce55f0260164cc0bd0
# mihawk-99/PS5_PayloadSDK: payload SDK v0.42 + the PS5 platform layer. Two pins, as
# PS5_DevilutionX has them: RADV is built against PS5_Vulkan's pin, the title
# links against PS5_DevilutionX's (ps5/tools/setup-sdk.sh); both are checked below
PS5_PAYLOAD_SDK_URL=https://github.com/mihawk-99/PS5_PayloadSDK.git
PS5_SDK_REV_RADV=b83202be73e930050e00de0f1b4d9ec46c0391bf   # 2026-09-28
PS5_SDK_REV_TITLE=611893fc25ef3e138f5bc2c90d829d8b58174cd2  # 2026-10-03
# (the SDK setup downloads ps5-payload-dev/sdk v0.42, ps5-payload-sdk.zip,
#  sha256 8cfbc7cd5811e719eb4f0c47eea668d3dc7b40bc8ab11c4a5031d40c23ec02da)
# griches/PS5_DevilutionX: SDL3 patch + PS5 video/audio/joystick drivers, platform layer,
# link script cmake/ps5/link-title.sh is adapted from (2026-10-12)
PS5_DEVILUTIONX_URL=https://github.com/griches/PS5_DevilutionX.git
PS5_DEVILUTIONX_REV=4dc807484de4bd1c1020da3d7d67a886c9dd6c3a
# libsdl-org/SDL: the tag PS5_DevilutionX's ps5/tools/setup-sdl.sh pins
SDL_TAG=release-3.4.10
SDL_REV=8e37db5e797b6167f3a00d697d816a684bd259c7
