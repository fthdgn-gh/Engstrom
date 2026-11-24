add_executable(replaycheck main.cpp)
target_link_libraries(replaycheck PRIVATE engstrom_game)
target_compile_options(replaycheck PRIVATE ${ENGSTROM_WARNINGS})
