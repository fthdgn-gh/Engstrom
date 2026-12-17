cmake_minimum_required(VERSION 3.24)
# The version, the one place it is written: the release tag is v<version>
# (CI checks it), the consoles' own version fields come from it, and the
# PS5's committed param.json must agree (cmake/ps5/ps5.cmake checks it).
# Releasing: docs/port/building.md, "Releases".
project(Engstrom VERSION 0.2.2 LANGUAGES C CXX)
# The consoles' forms of it, number for number: the PS5's contentVersion
# NN.NNN.NNN (0.0.1 -> 00.000.001; consoles and ProsperoStore compare it to
# find updates, so it only ever rises), the Vita's APP_VER NN.NN (0.0.1 ->
# 00.01: the minor and patch a digit each).
if(PROJECT_VERSION_MAJOR GREATER 99 OR PROJECT_VERSION_MINOR GREATER 999 OR PROJECT_VERSION_PATCH GREATER 999)
    message(FATAL_ERROR "version ${PROJECT_VERSION} does not fit the PS5's NN.NNN.NNN")
endif()
string(REGEX REPLACE "^(.)$" "0\\1" _major "${PROJECT_VERSION_MAJOR}")
string(REGEX REPLACE "^(.)$" "00\\1" _minor "${PROJECT_VERSION_MINOR}")
string(REGEX REPLACE "^(..)$" "0\\1" _minor "${_minor}")
string(REGEX REPLACE "^(.)$" "00\\1" _patch "${PROJECT_VERSION_PATCH}")
string(REGEX REPLACE "^(..)$" "0\\1" _patch "${_patch}")
set(ENGSTROM_CONTENT_VERSION "${_major}.${_minor}.${_patch}")
set(ENGSTROM_VITA_APP_VER "${_major}.${PROJECT_VERSION_MINOR}${PROJECT_VERSION_PATCH}")
if(VITA AND (PROJECT_VERSION_MINOR GREATER 9 OR PROJECT_VERSION_PATCH GREATER 9))
    message(FATAL_ERROR "version ${PROJECT_VERSION} does not fit the Vita's NN.NN (a digit for the minor and patch)")
endif()
# The PS5's param.json is committed (ProsperoStore reads it at the release
# tag), so it carries the version too; every build checks the two agree.
set(_param "${PROJECT_SOURCE_DIR}/cmake/ps5/sce_sys/param.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_param}")
file(READ "${_param}" _param_json)
string(JSON _param_version GET "${_param_json}" contentVersion)
if(NOT _param_version STREQUAL ENGSTROM_CONTENT_VERSION)
    message(FATAL_ERROR "cmake/ps5/sce_sys/param.json has contentVersion ${_param_version}; "
                        "version ${PROJECT_VERSION} needs ${ENGSTROM_CONTENT_VERSION}")
endif()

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
# The log's warnings, notes and diagnostics (core/log.h): with the developer
# tools by default; without, a build logs its errors alone.
option(ENGSTROM_LOGS "Log warnings, notes and diagnostics, not only errors" ${ENGSTROM_DEV_TOOLS})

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
# The Switch 2 (homebrew, libounce's toolchain): its own target and setup.
if(NINTENDO_SWITCH2)
    set(ENGSTROM_TARGET switch2)
    include(cmake/switch2/switch2.cmake)
endif()
message(STATUS "Target: ${ENGSTROM_TARGET}")

set(ENGSTROM_PLATFORM "sdl3" CACHE STRING "Platform backend (sdl3)")
set(ENGSTROM_GFX "sdl_gpu" CACHE STRING "Graphics backend (sdl_gpu, vitagl)")
set(ENGSTROM_AUDIO "sdl3" CACHE STRING "Audio output backend (sdl3)")
set_property(CACHE ENGSTROM_PLATFORM PROPERTY STRINGS sdl3)
set_property(CACHE ENGSTROM_GFX PROPERTY STRINGS sdl_gpu vitagl)
set_property(CACHE ENGSTROM_AUDIO PROPERTY STRINGS sdl3)

# iOS: its folder picker is Objective-C++ (src/platform/sdl3/ios_picked_folder.mm).
if(IOS)
    enable_language(OBJCXX)
endif()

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
