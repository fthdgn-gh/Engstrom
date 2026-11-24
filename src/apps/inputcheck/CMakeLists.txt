add_executable(inputcheck main.cpp)
target_link_libraries(inputcheck PRIVATE engstrom_input)
target_compile_options(inputcheck PRIVATE ${ENGSTROM_WARNINGS})
