add_executable(racecheck main.cpp)
target_link_libraries(racecheck PRIVATE engstrom_game)
target_compile_options(racecheck PRIVATE ${ENGSTROM_WARNINGS})
