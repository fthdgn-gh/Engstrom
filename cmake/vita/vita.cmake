# Engstrom on the PS Vita (homebrew; docs/port/vita.md). Included by the top
# CMakeLists.txt when VitaSDK's toolchain (vita.toolchain.cmake) sets VITA;
# configure with -DENGSTROM_VITA_DEPS=<the prefix tools/vita/build_deps.sh
# fills>.
#
# Graphics: SDL_gpu's Vulkan backend on vkvita (Vulkan 1.0 over sceGxm; the
# SPIR-V shaders become Cg, compiled on the console by libshacccg.suprx). So
# SDL3 is the one built by build_deps.sh with vkvita's patch and SDL_VULKAN
# on, never VitaSDK's own (which has no Vulkan).

if(NOT ENGSTROM_VITA_DEPS)
    message(FATAL_ERROR "ENGSTROM_VITA_DEPS is not set (the prefix tools/vita/build_deps.sh fills)")
endif()
include("${VITASDK}/share/vita.cmake" REQUIRED)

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
# libstdc++ turns threads on only when pthread_key_create is linked in
# (__gthread_active_p): pthread whole, or std::thread throws "Enable
# multithreading" (tools/vita/probe found it).
add_link_options(-Wl,--whole-archive -lpthread -Wl,--no-whole-archive)

# A VPK of `target`: LiveArea title ID `title` (four letters, five digits),
# name `name`. The extended memory budget (ATTRIBUTE2=12: ~356 MiB of main
# memory instead of ~247); the program sets its own heap size in it
# (_newlib_heap_size_user, else 128 MiB).
function(engstrom_vita_vpk target title name)
    set(VITA_MKSFOEX_FLAGS "-d PARENTAL_LEVEL=1 -d ATTRIBUTE2=12")
    vita_create_self(${target}.self ${target})
    vita_create_vpk(${target}.vpk ${title} ${target}.self VERSION 01.00 NAME "${name}")
endfunction()
