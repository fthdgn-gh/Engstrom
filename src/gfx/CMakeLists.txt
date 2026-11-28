# Graphics backend, selected with ENGSTROM_GFX (docs/port/architecture.md).

if(ENGSTROM_GFX STREQUAL "sdl_gpu")
    add_library(engstrom_gfx STATIC block_decode.cpp sdl_gpu/device_sdl_gpu.cpp sdl_gpu/gpu_buffers.cpp)
    target_link_libraries(engstrom_gfx PRIVATE SDL3::SDL3)
else()
    message(FATAL_ERROR "Unknown ENGSTROM_GFX '${ENGSTROM_GFX}'")
endif()

target_include_directories(engstrom_gfx PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(engstrom_gfx PUBLIC engstrom_core engstrom_platform)
target_compile_options(engstrom_gfx PRIVATE ${ENGSTROM_WARNINGS})
