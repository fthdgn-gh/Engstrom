# The exact revisions the Vita build uses (sourced by tools/vita/build_deps.sh).
# SPDX-License-Identifier: GPL-3.0-or-later

# DrDecki/vkvita: Vulkan 1.0 over sceGxm, SPIR-V translated to Cg on the console;
# also the SDL3 patch that gives SDL's Vita video driver Vulkan (2026-11-17)
VKVITA_URL=https://github.com/DrDecki/vkvita.git
VKVITA_REV=a20c565761ae8a90f96b5264f2b10865fcd83a60
# libsdl-org/SDL: main (3.5.0) on the day of vkvita's patches/sdl3-vita-vulkan.patch,
# which does not apply to release-3.4.20; built with SDL_VULKAN on (2026-11-17)
SDL_TAG=main
SDL_REV=8c8c0389b9147804e8f06e9dd3fb276f38e01955
