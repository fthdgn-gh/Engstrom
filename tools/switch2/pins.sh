# The exact revisions the Switch 2 build uses (sourced by tools/switch2/build_deps.sh).
# SPDX-License-Identifier: GPL-3.0-or-later

# ouncebrew's SDK packages (pkg.ouncebrew.org), installed into devkitPro:
# libounce (the system library, ISC / MIT) and OunceVK (Vulkan: Mesa's NVK, MIT)
OUNCEBREW_URL=https://pkg.ouncebrew.org
LIBOUNCE_PKG=libounce-20261127-1-any.pkg.tar.zst
LIBOUNCE_SHA256=5801b39badad7aa0444af3249dc43f84679c4ac61e9da9dcc9abffaad5b35d81
OUNCEVK_PKG=ouncevk-20261123.1-1-any.pkg.tar.zst
OUNCEVK_SHA256=c2ee3f72e5d30e745eff5b82efdaeac1ffdcfd590a1cf63bac9ecc6f9507654a
# nx-mod/sdl3-nx: SDL3 for the Switch, with tools/switch2/patches/sdl3-nx-switch2.patch
SDL3NX_URL=https://github.com/nx-mod/sdl3-nx.git
SDL3NX_REV=07ea26a3ca7b60bac414823f0f45e8738c61c217
