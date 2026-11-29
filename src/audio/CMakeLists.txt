# Audio: the portable mixer (and its streams, fed by a thread of their own),
# and the output backend selected with ENGSTROM_AUDIO
# (docs/port/architecture.md).

find_package(Threads REQUIRED)
add_library(engstrom_audio STATIC mixer.cpp stream.cpp feeder.cpp)
target_include_directories(engstrom_audio PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(engstrom_audio PUBLIC engstrom_core Threads::Threads)
target_compile_options(engstrom_audio PRIVATE ${ENGSTROM_WARNINGS})

if(ENGSTROM_AUDIO STREQUAL "sdl3")
    add_library(engstrom_audio_output STATIC sdl3/output_sdl3.cpp)
    target_link_libraries(engstrom_audio_output PRIVATE SDL3::SDL3)
else()
    message(FATAL_ERROR "Unknown ENGSTROM_AUDIO '${ENGSTROM_AUDIO}'")
endif()

target_include_directories(engstrom_audio_output PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(engstrom_audio_output PUBLIC engstrom_audio engstrom_core)
target_compile_options(engstrom_audio_output PRIVATE ${ENGSTROM_WARNINGS})
