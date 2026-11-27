# Engstrom on the PS5 (homebrew; docs/port/ps5.md). Included by the top
# CMakeLists.txt when the payload SDK's toolchain (prospero.cmake) sets PS5;
# tools/ps5/build.sh configures it with the folders below.
#
# SDL3 is the PS5 one: SDL with PS5_DevilutionX's patch (its video, audio and
# pad drivers) and SDL_GPU on, its Vulkan backend running on PS5_Vulkan's
# RADV; the program is linked into the console's title format by
# link-title.sh (adapted from PS5_DevilutionX's, MIT).

foreach(required ENGSTROM_PS5_SDL_DIR PS5_VULKAN_DIR PS5_DEVILUTIONX_DIR PS5_PAYLOAD_SDK)
    if(NOT ${required})
        message(FATAL_ERROR "${required} is not set (tools/ps5/build.sh sets it)")
    endif()
endforeach()
set(_engstrom_dx ${PS5_DEVILUTIONX_DIR}/ps5)

# As PS5_DevilutionX's ps5/cmake/ps5-game.cmake: frame pointers for the
# console's crash backtraces, Zen 2, init arrays in source order.
add_compile_options(-g1 -ffunction-sections -fdata-sections -fno-omit-frame-pointer -march=znver2)
set(CMAKE_C_COMPILER_LAUNCHER sh ${_engstrom_dx}/tools/cc-init-array.sh)
set(CMAKE_CXX_COMPILER_LAUNCHER sh ${_engstrom_dx}/tools/cc-init-array.sh)

# The console's platform layer (klog, splash, pad, audio) and the libc shims.
add_library(ps5_platform STATIC ${_engstrom_dx}/src/platform.c ${_engstrom_dx}/src/shims.c)
target_include_directories(ps5_platform PUBLIC ${_engstrom_dx}/src)
target_include_directories(ps5_platform PRIVATE ${ENGSTROM_PS5_SDL_DIR}/include)
set_target_properties(ps5_platform PROPERTIES ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
set(ENGSTROM_PS5_PLATFORM_ARCHIVE ${CMAKE_BINARY_DIR}/libps5_platform.a)

# SDL3's switches: PS5_DevilutionX's, with SDL_GPU on (cmake/Dependencies.cmake
# adds ENGSTROM_PS5_SDL_DIR). sdl.patch turns SDL_VIDEO_VULKAN on for the
# console itself; with SDL_GPU on that brings SDL_gpu's Vulkan backend.
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
set(SDL_GPU ON CACHE BOOL "" FORCE)
set(SDL_PS5_PORT_DIR ${_engstrom_dx}/sdl CACHE INTERNAL "")
set(SDL_PS5_PLATFORM_DIR ${_engstrom_dx}/src CACHE INTERNAL "")
set(SDL_UNIX_CONSOLE_BUILD ON CACHE BOOL "" FORCE)
foreach(off SDL_X11 SDL_WAYLAND SDL_KMSDRM SDL_RPI SDL_ROCKCHIP SDL_VIVANTE SDL_OFFSCREEN SDL_DUMMYVIDEO
        SDL_OPENGL SDL_OPENGLES SDL_VULKAN SDL_RENDER_VULKAN SDL_RENDER_GPU SDL_CAMERA SDL_OPENVR
        SDL_OSS SDL_ALSA SDL_JACK SDL_PIPEWIRE SDL_PULSEAUDIO SDL_SNDIO SDL_DISKAUDIO SDL_DUMMYAUDIO
        SDL_DBUS SDL_IBUS SDL_LIBURING SDL_LIBUDEV SDL_HIDAPI SDL_HIDAPI_LIBUSB SDL_VIRTUAL_JOYSTICK
        SDL_DLOPEN_NOTES SDL_DEPS_SHARED SDL_ASSEMBLY_UNUSED)
    set(${off} OFF CACHE BOOL "" FORCE)
endforeach()
include_directories(SYSTEM ${PS5_VULKAN_DIR}/.deps/native/radv-release/include)

# Every program is linked by link-title.sh: PS5_Vulkan's recipe (RADV whole,
# the platform layer, the CRT, the console's executable format) and the
# title's folder, in PS5_DIST_DIR.
set(_engstrom_ps5_link
    "bash ${CMAKE_SOURCE_DIR}/cmake/ps5/link-title.sh ${CMAKE_BINARY_DIR} ${PS5_VULKAN_DIR} ${PS5_PAYLOAD_SDK} ${PS5_DEVILUTIONX_DIR} --whole-archive ${ENGSTROM_PS5_PLATFORM_ARCHIVE} --no-whole-archive <OBJECTS> <LINK_LIBRARIES>")
set(CMAKE_C_LINK_EXECUTABLE "${_engstrom_ps5_link}")
set(CMAKE_CXX_LINK_EXECUTABLE "${_engstrom_ps5_link}")

# The game's executable: the platform layer built first and its archive a
# link input (it is linked whole by the link line above).
function(engstrom_ps5_title target)
    add_dependencies(${target} ps5_platform)
    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS ${ENGSTROM_PS5_PLATFORM_ARCHIVE})
    target_include_directories(${target} PRIVATE ${_engstrom_dx}/src)
endfunction()
