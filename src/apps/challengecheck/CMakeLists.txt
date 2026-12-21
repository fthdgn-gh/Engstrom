add_executable(challengecheck main.cpp)
target_link_libraries(challengecheck PRIVATE engstrom_game)
target_compile_options(challengecheck PRIVATE ${ENGSTROM_WARNINGS})
