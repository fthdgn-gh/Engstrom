add_executable(soundcheck main.cpp)
target_link_libraries(soundcheck PRIVATE engstrom_assets engstrom_audio_output)
target_compile_options(soundcheck PRIVATE ${ENGSTROM_WARNINGS})
