# Engstrom on the Switch 2 (homebrew; docs/port/switch2.md). Included by the
# top CMakeLists.txt when libounce's toolchain (Switch2.cmake) sets
# NINTENDO_SWITCH2.
#
# Graphics: SDL_gpu's Vulkan backend on OunceVK (Mesa's NVK). SDL3 is
# nx-mod/sdl3-nx with tools/switch2/patches/sdl3-nx-switch2.patch, built by
# tools/switch2/build_deps.sh into ENGSTROM_SWITCH2_DEPS.

if(NOT ENGSTROM_SWITCH2_DEPS)
    message(FATAL_ERROR "ENGSTROM_SWITCH2_DEPS is not set (the prefix tools/switch2/build_deps.sh fills)")
endif()
# Found here, before cmake/Dependencies.cmake looks for SDL3 itself.
set(SDL3_DIR "${ENGSTROM_SWITCH2_DEPS}/lib/cmake/SDL3" CACHE PATH "SDL3 for the Switch 2 (tools/switch2/build_deps.sh)" FORCE)
find_package(SDL3 REQUIRED CONFIG)

# The NRO of `target`: its name `name` and author `author` in the NACP (what
# hbmenu and the stores show), the icon cmake/switch2/icon.jpg (made by
# tools/make_branding.py), and in its romfs the repository's FOLDERS whole
# (config, data: romfs:/config/... beside the program, SDL's base path) and
# after FILES pairs of a file and its place in the romfs.
function(engstrom_switch2_nro target name author)
    cmake_parse_arguments(NRO "" "" "FOLDERS;FILES" ${ARGN})
    set(romfs "${CMAKE_CURRENT_BINARY_DIR}/${target}-romfs")
    set(commands COMMAND ${CMAKE_COMMAND} -E rm -rf "${romfs}" COMMAND ${CMAKE_COMMAND} -E make_directory "${romfs}")
    set(depends)
    foreach(folder ${NRO_FOLDERS})
        file(GLOB_RECURSE files CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/${folder}/*")
        list(APPEND depends ${files})
        list(APPEND commands COMMAND ${CMAKE_COMMAND} -E copy_directory "${PROJECT_SOURCE_DIR}/${folder}" "${romfs}/${folder}")
    endforeach()
    while(NRO_FILES)
        list(POP_FRONT NRO_FILES source place)
        list(APPEND depends "${source}")
        list(APPEND commands COMMAND ${CMAKE_COMMAND} -E copy "${source}" "${romfs}/${place}")
    endwhile()
    add_custom_command(OUTPUT "${romfs}.stamp" ${commands} COMMAND ${CMAKE_COMMAND} -E touch "${romfs}.stamp"
                       DEPENDS ${depends} COMMENT "Gathering the romfs of ${target}.nro" VERBATIM)
    add_custom_target(${target}_romfs DEPENDS "${romfs}.stamp")

    set(nacp "${CMAKE_CURRENT_BINARY_DIR}/${target}.nacp")
    nx_generate_nacp(OUTPUT "${nacp}" NAME "${name}" AUTHOR "${author}" VERSION "${PROJECT_VERSION}")
    set(icon "${PROJECT_SOURCE_DIR}/cmake/switch2/icon.jpg")
    set(nro "${CMAKE_CURRENT_BINARY_DIR}/${target}.nro")
    add_custom_command(OUTPUT "${nro}"
                       COMMAND "${NX_ELF2NRO_EXE}" "$<TARGET_FILE:${target}>" "${nro}" "--icon=${icon}" "--nacp=${nacp}"
                               "--romfsdir=${romfs}"
                       DEPENDS ${target} ${target}_romfs "${romfs}.stamp" "${nacp}" "${icon}"
                       COMMENT "Building ${target}.nro" VERBATIM)
    add_custom_target(${target}_nro ALL DEPENDS "${nro}")
endfunction()
