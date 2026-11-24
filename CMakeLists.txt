cmake_minimum_required(VERSION 3.24)
project(Engstrom LANGUAGES C CXX)

# Architecture and layering: docs/port/architecture.md

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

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

enable_testing()
add_subdirectory(tests)
