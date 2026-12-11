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

# Mbed TLS (Apache-2.0): HTTPS for getting mods (src/net, docs/port/modding.md,
# "Getting mods"), the same on every target. Always built from its release,
# never the system's: our config (cmake/mbedtls/config.h) leaves out its
# Unix-and-Windows-only parts, and each target's random bytes come from
# cmake/mbedtls/entropy.c, built into it.
FetchContent_Declare(mbedtls
    URL https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.8/mbedtls-3.6.8.tar.bz2
    URL_HASH SHA256=bc54b818e87f49c0b3281dd85d24adaede0e63b4e822e3fbd49c005a38b9595b
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    EXCLUDE_FROM_ALL)
set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(GEN_FILES OFF CACHE BOOL "" FORCE)  # the release has them
set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "" FORCE)
set(USE_SHARED_MBEDTLS_LIBRARY OFF CACHE BOOL "" FORCE)
set(USE_STATIC_MBEDTLS_LIBRARY ON CACHE BOOL "" FORCE)
set(MBEDTLS_USER_CONFIG_FILE "${CMAKE_CURRENT_LIST_DIR}/mbedtls/config.h" CACHE FILEPATH "" FORCE)
FetchContent_MakeAvailable(mbedtls)
target_sources(mbedcrypto PRIVATE ${CMAKE_CURRENT_LIST_DIR}/mbedtls/entropy.c)

# stb_truetype (public domain / MIT): draws Engstrom's own font
# (data/fonts, play::TextFont: the error screen). One header, pinned.
FetchContent_Declare(stb_truetype
    URL https://raw.githubusercontent.com/nothings/stb/6b5799bae8a1fe3792691ef4b72ae26434c3e799/stb_truetype.h
    URL_HASH SHA256=428cfe93520f2aed5e413a220b0db5bba5b17e2ebe5a64e4a8efa9eeeb67ec5f
    DOWNLOAD_NO_EXTRACT TRUE)
FetchContent_MakeAvailable(stb_truetype)
add_library(stb_truetype INTERFACE)
target_include_directories(stb_truetype SYSTEM INTERFACE ${stb_truetype_SOURCE_DIR})

# zstd (BSD): unpacks J1CustomCars' .j1car car packages (assets/car/car_package.h,
# docs/port/modding.md). Its decoder only, plain C (no assembly, no threads,
# no legacy formats, no tracing hooks: their weak symbols fail the PS5 link),
# built here from the pinned release.
FetchContent_Declare(zstd
    URL https://github.com/facebook/zstd/releases/download/v1.5.7/zstd-1.5.7.tar.gz
    URL_HASH SHA256=eb33e51f49a15e023950cd7825ca74a4a2b43db8354825ac24fc1b7ee09e6fa3
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(zstd)
add_library(zstd_decoder STATIC
    ${zstd_SOURCE_DIR}/lib/common/debug.c
    ${zstd_SOURCE_DIR}/lib/common/entropy_common.c
    ${zstd_SOURCE_DIR}/lib/common/error_private.c
    ${zstd_SOURCE_DIR}/lib/common/fse_decompress.c
    ${zstd_SOURCE_DIR}/lib/common/xxhash.c
    ${zstd_SOURCE_DIR}/lib/common/zstd_common.c
    ${zstd_SOURCE_DIR}/lib/decompress/huf_decompress.c
    ${zstd_SOURCE_DIR}/lib/decompress/zstd_ddict.c
    ${zstd_SOURCE_DIR}/lib/decompress/zstd_decompress.c
    ${zstd_SOURCE_DIR}/lib/decompress/zstd_decompress_block.c)
target_include_directories(zstd_decoder SYSTEM PUBLIC ${zstd_SOURCE_DIR}/lib)
target_compile_definitions(zstd_decoder PRIVATE ZSTD_DISABLE_ASM=1 ZSTD_LEGACY_SUPPORT=0 ZSTD_TRACE=0)
set_target_properties(zstd_decoder PROPERTIES POSITION_INDEPENDENT_CODE ON)

# SDL3: windowing, input and the GPU API used by the sdl_gpu backend.
if(PS5)
    # The PS5's: SDL with the console's drivers (cmake/ps5/ps5.cmake).
    add_subdirectory(${ENGSTROM_PS5_SDL_DIR} ${CMAKE_BINARY_DIR}/sdl EXCLUDE_FROM_ALL)
elseif(ENGSTROM_PLATFORM STREQUAL "sdl3" OR ENGSTROM_GFX STREQUAL "sdl_gpu")
    find_package(SDL3 CONFIG QUIET)
    if(NOT SDL3_FOUND)
        # cmake/sdl3/*.patch: our fixes to it (Direct3D 12's descriptor
        # heaps overflowing in a race, docs/port/building.md).
        find_package(Git REQUIRED)
        FetchContent_Declare(SDL3
            GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
            GIT_TAG release-3.4.22
            GIT_SHALLOW TRUE
            PATCH_COMMAND ${CMAKE_COMMAND} -DGIT=${GIT_EXECUTABLE} -P ${CMAKE_CURRENT_LIST_DIR}/sdl3/apply_patches.cmake
            EXCLUDE_FROM_ALL)
        set(SDL_SHARED OFF CACHE BOOL "" FORCE)
        set(SDL_STATIC ON CACHE BOOL "" FORCE)
        set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
        FetchContent_MakeAvailable(SDL3)
    endif()
endif()
