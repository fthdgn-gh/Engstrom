# Readers for the game's file formats (docs/formats/), by area: car, track,
# graphics, effects, audio, frontend, career.

add_library(engstrom_assets STATIC
    audio/audio_bank.cpp
    audio/engine_sound_tables.cpp
    career/career_files.cpp
    car/boh_model.cpp
    car/car_defs.cpp
    car/car_dynamics.cpp
    car/car_package.cpp
    car/car_tool_settings.cpp
    car/collision_shape.cpp
    car/performance_parts.cpp
    effects/effect_defs.cpp
    effects/light_flare.cpp
    effects/surface_effects.cpp
    frontend/arcade_races.cpp
    frontend/crews.cpp
    frontend/car_groups.cpp
    frontend/challenge_series.cpp
    frontend/game_text.cpp
    frontend/profile_save.cpp
    frontend/languages.cpp
    frontend/high_scores.cpp
    frontend/movie_info.cpp
    frontend/hud_size.cpp
    frontend/ui_patch.cpp
    frontend/ui_window.cpp
    graphics/d8f_font.cpp
    graphics/letter_marks.cpp
    graphics/truetype_font.cpp
    graphics/d8m_mesh.cpp
    graphics/dds_texture.cpp
    graphics/game_texture.cpp
    graphics/ddt_texture.cpp
    graphics/pmd_material.cpp
    track/atmosphere.cpp
    track/byte_map.cpp
    track/city_layout.cpp
    track/district.cpp
    track/intro_camera.cpp
    track/route_spline.cpp
    track/track_collision.cpp
    track/track_files.cpp
)
target_link_libraries(engstrom_assets PUBLIC engstrom_core PRIVATE zstd_decoder stb_truetype)
target_compile_options(engstrom_assets PRIVATE ${ENGSTROM_WARNINGS})
