add_executable(gfxcheck main.cpp)
target_link_libraries(gfxcheck PRIVATE engstrom_gfx engstrom_platform engstrom_core)
target_compile_options(gfxcheck PRIVATE ${ENGSTROM_WARNINGS})
# The Vita's first test of the graphics backend (cmake/vita/vita.cmake).
if(VITA)
    engstrom_vita_vpk(gfxcheck ENGS90010 "Engstrom gfxcheck")
endif()
