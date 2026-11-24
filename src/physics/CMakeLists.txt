# Physics: the game's vehicle and rigid-body simulation.

add_library(engstrom_physics STATIC
    body_collision.cpp
    collision_mesh.cpp
    powertrain.cpp
    tyre.cpp
    vehicle.cpp
)
target_link_libraries(engstrom_physics PUBLIC engstrom_assets)
target_compile_options(engstrom_physics PRIVATE ${ENGSTROM_WARNINGS})
