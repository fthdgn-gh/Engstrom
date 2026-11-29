# Graphics backend, selected with ENGSTROM_GFX (docs/port/architecture.md).

if(ENGSTROM_GFX STREQUAL "sdl_gpu")
    add_library(engstrom_gfx STATIC block_decode.cpp sdl_gpu/device_sdl_gpu.cpp sdl_gpu/gpu_buffers.cpp)
    target_link_libraries(engstrom_gfx PRIVATE SDL3::SDL3)
elseif(ENGSTROM_GFX STREQUAL "vitagl")
    # The PS Vita's (cmake/vita/vita.cmake): vitaGL from VitaSDK, its Cg
    # shaders put into the program as text (compiled on the console).
    set(shader_dir ${CMAKE_CURRENT_SOURCE_DIR}/vitagl/shaders)
    set(shader_inc ${CMAKE_CURRENT_BINARY_DIR}/vitagl_shaders.inc)
    set(text "// Made by src/gfx/CMakeLists.txt from src/gfx/vitagl/shaders/*.cg.\n")
    foreach(shader model_vertex:kModelVertexCg model_fragment:kModelFragmentCg present:kPresentCg)
        string(REPLACE ":" ";" pair ${shader})
        list(GET pair 0 file)
        list(GET pair 1 name)
        file(READ ${shader_dir}/${file}.cg source)
        string(APPEND text "const char ${name}[] = R\"cg(${source})cg\";\n")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${shader_dir}/${file}.cg)
    endforeach()
    file(CONFIGURE OUTPUT ${shader_inc} CONTENT "${text}" @ONLY)
    add_library(engstrom_gfx STATIC block_decode.cpp vitagl/device_vitagl.cpp vitagl/draw_profile.cpp
                                    vitagl/programs.cpp)
    target_include_directories(engstrom_gfx PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
    # A measuring build (vitagl/draw_profile.h; tools/vita/build.sh --profile).
    option(ENGSTROM_VITAGL_PROFILE "Measure the vitaGL backend's draws" OFF)
    if(ENGSTROM_VITAGL_PROFILE)
        target_compile_definitions(engstrom_gfx PRIVATE ENGSTROM_VITAGL_PROFILE)
    endif()
    target_link_libraries(engstrom_gfx PUBLIC vitaGL vitashark SceShaccCgExt mathneon taihen_stub SceShaccCg_stub
                                              SceKernelDmacMgr_stub SceGxm_stub SceDisplay_stub SceCommonDialog_stub
                                              SceAppUtil_stub SceAppMgr_stub SceRazorCapture_stub)
else()
    message(FATAL_ERROR "Unknown ENGSTROM_GFX '${ENGSTROM_GFX}'")
endif()

target_include_directories(engstrom_gfx PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(engstrom_gfx PUBLIC engstrom_core engstrom_platform)
target_compile_options(engstrom_gfx PRIVATE ${ENGSTROM_WARNINGS})
