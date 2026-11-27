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
if(CMAKE_BUILD_TYPE STREQUAL "Release")
    set(ENGSTROM_DEV_TOOLS_DEFAULT OFF)
else()
    set(ENGSTROM_DEV_TOOLS_DEFAULT ON)
endif()
option(ENGSTROM_DEV_TOOLS "Build the developer tools and testing options" ${ENGSTROM_DEV_TOOLS_DEFAULT})

set(ENGSTROM_PLATFORM "sdl3" CACHE STRING "Platform backend (sdl3)")
set(ENGSTROM_GFX "sdl_gpu" CACHE STRING "Graphics backend (sdl_gpu)")
set(ENGSTROM_AUDIO "sdl3" CACHE STRING "Audio output backend (sdl3)")
set_property(CACHE ENGSTROM_PLATFORM PROPERTY STRINGS sdl3)
set_property(CACHE ENGSTROM_GFX PROPERTY STRINGS sdl_gpu)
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
