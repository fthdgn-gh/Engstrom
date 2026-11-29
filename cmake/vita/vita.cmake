# Engstrom on the PS Vita (homebrew; docs/port/vita.md). Included by the top
# CMakeLists.txt when VitaSDK's toolchain (vita.toolchain.cmake) sets VITA.
#
# Graphics (ENGSTROM_GFX):
# - vitagl (the default): vitaGL, OpenGL ES over sceGxm, with the Vita's own
#   Cg shaders (src/gfx/vitagl), compiled on the console by libshacccg.suprx.
#   SDL3 (window, input, audio) is VitaSDK's own.
# - sdl_gpu: SDL_gpu's Vulkan backend on vkvita (Vulkan 1.0 over sceGxm), the
#   first route, kept to compare: SDL3 is the one tools/vita/build_deps.sh
#   builds with vkvita's patch (configure with -DENGSTROM_VITA_DEPS=<its
#   prefix>). A race ran at 3-5 fps there (docs/port/vita.md).

include("${VITASDK}/share/vita.cmake" REQUIRED)
set(ENGSTROM_GFX "vitagl" CACHE STRING "Graphics backend (vitagl, sdl_gpu)")

if(ENGSTROM_GFX STREQUAL "sdl_gpu")
    if(NOT ENGSTROM_VITA_DEPS)
        message(FATAL_ERROR "ENGSTROM_VITA_DEPS is not set (the prefix tools/vita/build_deps.sh fills)")
    endif()
    # Found here, before cmake/Dependencies.cmake looks for SDL3 itself; the
    # toolchain's search root would otherwise find VitaSDK's.
    set(SDL3_DIR "${ENGSTROM_VITA_DEPS}/lib/cmake/SDL3" CACHE PATH "SDL3 with Vulkan (tools/vita/build_deps.sh)" FORCE)
    set(VkVita_DIR "${ENGSTROM_VITA_DEPS}/lib/cmake/VkVita" CACHE PATH "vkvita (tools/vita/build_deps.sh)" FORCE)
    find_package(SDL3 REQUIRED CONFIG COMPONENTS SDL3-static)
    find_package(VkVita REQUIRED CONFIG)
    # SDL's Vulkan driver takes vkGetInstanceProcAddr from the linked vkvita:
    # vkvita after SDL on every link, and the symbol kept although only SDL
    # asks for it.
    set_property(TARGET SDL3::SDL3-static APPEND PROPERTY INTERFACE_LINK_LIBRARIES VkVita::vkvita)
    add_link_options(-Wl,--undefined=vkGetInstanceProcAddr)
else()
    set(SDL3_DIR "${VITASDK}/arm-vita-eabi/lib/cmake/SDL3" CACHE PATH "VitaSDK's SDL3" FORCE)
    find_package(SDL3 REQUIRED CONFIG)
    # vitaGL's GLSL translator is C++: its runtime after every library.
    link_libraries(stdc++)
endif()
# libstdc++ turns threads on only when pthread_key_create is linked in
# (__gthread_active_p): pthread whole, or std::thread throws "Enable
# multithreading" (tools/vita/probe found it).
add_link_options(-Wl,--whole-archive -lpthread -Wl,--no-whole-archive)
# Room after the code for what vita-elf-create appends to it (module info,
# imports: ~4.5 KiB): VitaSDK's linker script starts the data at the next
# 64 KiB after the code, so without headroom whether it fits depends on
# where the code happens to end ("segment 1 overlaps"). Address space only.
add_link_options(-Wl,--defsym=__sce_headroom=0x8000)

# A VPK of `target`: LiveArea title ID `title` (four letters, five digits),
# name `name`, with the extended memory budget (ATTRIBUTE2=12: ~356 MiB of
# main memory instead of ~247; the heap size is the platform layer's,
# src/platform/sdl3). After FOLDERS, folders of the repository packed in
# whole (config, data: app0:config/... beside the program); after FILES,
# pairs of a file and its place in the VPK.
function(engstrom_vita_vpk target title name)
    cmake_parse_arguments(VPK "" "" "FOLDERS;FILES" ${ARGN})
    set(packed)
    foreach(folder ${VPK_FOLDERS})
        file(GLOB_RECURSE files RELATIVE "${PROJECT_SOURCE_DIR}" CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/${folder}/*")
        foreach(file ${files})
            list(APPEND packed FILE "${PROJECT_SOURCE_DIR}/${file}" "${file}")
        endforeach()
    endforeach()
    while(VPK_FILES)
        list(POP_FRONT VPK_FILES source place)
        list(APPEND packed FILE "${source}" "${place}")
    endwhile()
    set(VITA_MKSFOEX_FLAGS "-d PARENTAL_LEVEL=1 -d ATTRIBUTE2=12")
    vita_create_self(${target}.self ${target})
    vita_create_vpk(${target}.vpk ${title} ${target}.self VERSION ${ENGSTROM_VITA_APP_VER} NAME "${name}" ${packed})
endfunction()
