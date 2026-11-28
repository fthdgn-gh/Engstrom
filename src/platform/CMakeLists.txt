# Platform backend, selected with ENGSTROM_PLATFORM (docs/port/architecture.md).

if(ENGSTROM_PLATFORM STREQUAL "sdl3")
    add_library(engstrom_platform STATIC settings_folder.cpp sdl3/platform_sdl3.cpp)
    target_link_libraries(engstrom_platform PUBLIC SDL3::SDL3 engstrom_core)
else()
    message(FATAL_ERROR "Unknown ENGSTROM_PLATFORM '${ENGSTROM_PLATFORM}'")
endif()

target_include_directories(engstrom_platform PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_compile_definitions(engstrom_platform PRIVATE ENGSTROM_TARGET_NAME="${ENGSTROM_TARGET}")  # platform::target
if(VITA)
    target_link_libraries(engstrom_platform PRIVATE ScePower_stub)  # the clocks
endif()
target_compile_options(engstrom_platform PRIVATE ${ENGSTROM_WARNINGS})
