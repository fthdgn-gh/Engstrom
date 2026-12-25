# What is drawn: cars, tracks, effects and UI screens, on the gfx backend.

add_library(engstrom_scene STATIC
    car/car_model.cpp
    car/ground_decal.cpp
    car/projected_shadow.cpp
    effects/effect_material.cpp
    effects/ground_rush_effect.cpp
    effects/leaves_effect.cpp
    effects/light_flares.cpp
    effects/particle_effect.cpp
    effects/quad_batch.cpp
    effects/rain_effect.cpp
    effects/screen_drops.cpp
    effects/skid_marks.cpp
    effects/smoke_effect.cpp
    effects/sparks_effect.cpp
    city/city_ground.cpp
    city/city_scene.cpp
    environment.cpp
    gpu_upload.cpp
    track/spline_movers.cpp
    track/sun.cpp
    track/shadow_atlas.cpp
    track/track_batches.cpp
    track/arrow_boards.cpp
    track/roadside_pieces.cpp
    track/track_model.cpp
    track/tree_wind.cpp
    prop_materials.cpp
    prop_model.cpp
    view_atmosphere.cpp
    ui/district_map.cpp
    ui/race_map.cpp
    ui/ui_screen.cpp
)
target_link_libraries(engstrom_scene PUBLIC engstrom_assets engstrom_gfx)
target_compile_options(engstrom_scene PRIVATE ${ENGSTROM_WARNINGS})
