# Races and game modes (the career too): sessions, opponents, cameras, race audio and the HUD.

add_library(engstrom_game STATIC
    ai/ai_controls.cpp
    ai/ai_driver.cpp
    ai/ai_recovery.cpp
    ai/ai_temperament.cpp
    ai/ai_traffic.cpp
    ai/race_line_geometry.cpp
    arcade/arcade_progress.cpp
    arcade/arcade_unlocks.cpp
    audio/car_effects.cpp
    audio/car_sounds.cpp
    audio/engine_sound.cpp
    audio/engine_voices.cpp
    audio/race_audio.cpp
    camera/camera_shake.cpp
    camera/chase_camera.cpp
    camera/track_intro.cpp
    camera/tv_camera.cpp
    career/career.cpp
    career/career_cars.cpp
    career/career_tuning.cpp
    career/career_dyno.cpp
    career/career_styling.cpp
    career/career_data.cpp
    career/career_hosting.cpp
    career/career_bets.cpp
    career/career_meeting.cpp
    career/career_phone.cpp
    career/career_race.cpp
    career/career_results.cpp
    career/career_save.cpp
    career/career_state.cpp
    custom/custom_race.cpp
    hud/race_hud.cpp
    options/options.cpp
    race/car_damage.cpp
    race/car_looks.cpp
    race/car_value.cpp
    race/damage_shape.cpp
    race/fitted_parts.cpp
    race/force_feedback.cpp
    race/player_input.cpp
    race/race_car.cpp
    race/race_progress.cpp
    race/race_spec.cpp
    race/race_session.cpp
    race/show_off.cpp
    race/show_off_zones.cpp
    race/race_track.cpp
    race/replay.cpp
    race/route_line.cpp
    race/track_zones.cpp
    race/weather.cpp
)
target_link_libraries(engstrom_game PUBLIC engstrom_physics engstrom_audio)
target_compile_options(engstrom_game PRIVATE ${ENGSTROM_WARNINGS})
