# Third-party libraries. Each is used from the system when available and
# otherwise downloaded and built by CMake, so a fresh clone builds with only
# CMake, a compiler and Ninja installed.

include(FetchContent)

# zlib: decompresses .dat archive chunks (docs/formats/dat-archive.md).
find_package(ZLIB QUIET)
if(NOT ZLIB_FOUND)
    FetchContent_Declare(zlib
        GIT_REPOSITORY https://github.com/madler/zlib.git
        GIT_TAG v1.3.1
        GIT_SHALLOW TRUE
        EXCLUDE_FROM_ALL)
    set(ZLIB_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(zlib)
    add_library(ZLIB::ZLIB ALIAS zlibstatic)
    # zlib's generated zconf.h lives in its build directory.
    target_include_directories(zlibstatic INTERFACE ${zlib_SOURCE_DIR} ${zlib_BINARY_DIR})
endif()

# toml++: reads the port's own config files (config/*.toml, docs/port/modding.md).
# Compiled once in core/config_file.cpp rather than header-only in every user.
find_package(tomlplusplus CONFIG QUIET)
if(NOT tomlplusplus_FOUND)
    FetchContent_Declare(tomlplusplus
        GIT_REPOSITORY https://github.com/marzer/tomlplusplus.git
        GIT_TAG v3.4.0
        GIT_SHALLOW TRUE
        EXCLUDE_FROM_ALL)
    FetchContent_MakeAvailable(tomlplusplus)
endif()

# SDL3: windowing, input and the GPU API used by the sdl_gpu backend.
if(PS5)
    # The PS5's: SDL with the console's drivers (cmake/ps5/ps5.cmake).
    add_subdirectory(${ENGSTROM_PS5_SDL_DIR} ${CMAKE_BINARY_DIR}/sdl EXCLUDE_FROM_ALL)
elseif(ENGSTROM_PLATFORM STREQUAL "sdl3" OR ENGSTROM_GFX STREQUAL "sdl_gpu")
    find_package(SDL3 CONFIG QUIET)
    if(NOT SDL3_FOUND)
        FetchContent_Declare(SDL3
            GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
            GIT_TAG release-3.2.10
            GIT_SHALLOW TRUE
            EXCLUDE_FROM_ALL)
        set(SDL_SHARED OFF CACHE BOOL "" FORCE)
        set(SDL_STATIC ON CACHE BOOL "" FORCE)
        set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
        FetchContent_MakeAvailable(SDL3)
    endif()
endif()
