# Cross-building Engstrom for Linux on ARM64 (aarch64) from an x86-64 Linux
# (docs/port/building.md, "ARM64"): Ubuntu's aarch64-linux-gnu compiler and
# the arm64 libraries of its multiarch packages. With qemu-user installed,
# the tests and the check tools run under it.
#
#   cmake -S . -B build-arm64 -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/linux-aarch64.cmake

set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)

set(CMAKE_C_COMPILER aarch64-linux-gnu-gcc)
set(CMAKE_CXX_COMPILER aarch64-linux-gnu-g++)
set(CMAKE_LIBRARY_ARCHITECTURE aarch64-linux-gnu)

# Libraries and headers from the target's side, programs from the host's.
set(CMAKE_FIND_ROOT_PATH /usr/aarch64-linux-gnu)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY BOTH)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE BOTH)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE BOTH)

# pkg-config (SDL3's window and sound libraries) reads the arm64 .pc files.
set(ENV{PKG_CONFIG_LIBDIR} "/usr/lib/aarch64-linux-gnu/pkgconfig:/usr/share/pkgconfig")

# The tests (ctest) run under QEMU.
find_program(ENGSTROM_QEMU_AARCH64 qemu-aarch64)
if(ENGSTROM_QEMU_AARCH64)
    set(CMAKE_CROSSCOMPILING_EMULATOR ${ENGSTROM_QEMU_AARCH64} -L /usr/aarch64-linux-gnu)
endif()
