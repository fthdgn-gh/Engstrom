add_executable(careercheck main.cpp)
target_link_libraries(careercheck PRIVATE engstrom_game)
target_compile_options(careercheck PRIVATE ${ENGSTROM_WARNINGS})
