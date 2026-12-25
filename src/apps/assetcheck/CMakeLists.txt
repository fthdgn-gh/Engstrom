add_executable(assetcheck main.cpp city_check.cpp)
target_link_libraries(assetcheck PRIVATE engstrom_assets engstrom_game engstrom_physics engstrom_scene)
target_compile_options(assetcheck PRIVATE ${ENGSTROM_WARNINGS})
