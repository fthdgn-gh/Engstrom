cmake_minimum_required(VERSION 3.24)
project(Engstrom LANGUAGES C CXX)

# Architecture and layering: docs/port/architecture.md

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Developer tools: the viewer and the check tools, the tests, and the game's
# testing options (--keys, --settings, --shots...). On by default, off for a
# Release build: a release is the game alone (docs/port/building.md).
if(CMAKE_BUILD_TYPE STREQUAL "Release" OR PS5)
    set(ENGSTROM_DEV_TOOLS_DEFAULT OFF)
else()
    set(ENGSTROM_DEV_TOOLS_DEFAULT ON)
endif()
option(ENGSTROM_DEV_TOOLS "Build the developer tools and testing options" ${ENGSTROM_DEV_TOOLS_DEFAULT})

# The target as the build folders name it, <platform>-<arch>: windows-x64,
# windows-arm64, linux-x64, linux-arm64, macos-arm64... (CMakePresets.json:
# build/<preset>; FFmpeg per target in build/deps/ffmpeg-<target>).
string(TOLOWER "${CMAKE_SYSTEM_NAME}" _engstrom_platform)
if(_engstrom_platform STREQUAL "darwin")
    set(_engstrom_platform macos)
endif()
string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" _engstrom_arch)
# macOS builds for the architecture asked for, which may not be the host's
# (an Intel build on Apple silicon).
if(APPLE AND CMAKE_OSX_ARCHITECTURES)
    string(TOLOWER "${CMAKE_OSX_ARCHITECTURES}" _engstrom_arch)
endif()
if(_engstrom_arch MATCHES "^(x86_64|amd64|x64)$")
    set(_engstrom_arch x64)
elseif(_engstrom_arch MATCHES "^(aarch64|arm64)$")
    set(_engstrom_arch arm64)
endif()
set(ENGSTROM_TARGET "${_engstrom_platform}-${_engstrom_arch}")
# The PS5 (homebrew, the payload SDK's toolchain): its own target and setup.
if(PS5)
    set(ENGSTROM_TARGET ps5)
    include(cmake/ps5/ps5.cmake)
endif()
# The PS Vita (homebrew, VitaSDK's toolchain): its own target and setup.
if(VITA)
    set(ENGSTROM_TARGET vita)
    include(cmake/vita/vita.cmake)
endif()
message(STATUS "Target: ${ENGSTROM_TARGET}")

set(ENGSTROM_PLATFORM "sdl3" CACHE STRING "Platform backend (sdl3)")
set(ENGSTROM_GFX "sdl_gpu" CACHE STRING "Graphics backend (sdl_gpu, vitagl)")
set(ENGSTROM_AUDIO "sdl3" CACHE STRING "Audio output backend (sdl3)")
set_property(CACHE ENGSTROM_PLATFORM PROPERTY STRINGS sdl3)
set_property(CACHE ENGSTROM_GFX PROPERTY STRINGS sdl_gpu vitagl)
set_property(CACHE ENGSTROM_AUDIO PROPERTY STRINGS sdl3)

include(cmake/Dependencies.cmake)

if(MSVC)
    set(ENGSTROM_WARNINGS /W4 /permissive- /utf-8)
else()
    set(ENGSTROM_WARNINGS -Wall -Wextra -Wpedantic)
endif()

add_subdirectory(src)

if(ENGSTROM_DEV_TOOLS)
    enable_testing()
    add_subdirectory(tests)
endif()
