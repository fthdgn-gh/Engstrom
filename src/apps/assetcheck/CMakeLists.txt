add_executable(assetcheck main.cpp)
target_link_libraries(assetcheck PRIVATE engstrom_assets engstrom_game engstrom_physics)
target_compile_options(assetcheck PRIVATE ${ENGSTROM_WARNINGS})
