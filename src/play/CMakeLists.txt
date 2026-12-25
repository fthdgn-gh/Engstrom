# The race as it is played and shown: the session driven by the player's
# input or a replay, the cars and the track's effects, the race's sound, its
# screens (HUD, finish, results, replay). Shared by the game and the viewer.

add_library(engstrom_play STATIC
    car_visuals.cpp
    controls_preset.cpp
    mod_downloads.cpp
    player_controls.cpp
    controls_screen.cpp
    error_screen.cpp
    error_texts.cpp
    exposure.cpp
    frame_stats.cpp
    front_end_audio.cpp
    front_end_window.cpp
    game_folder.cpp
    game_install.cpp
    ghost_car.cpp
    hud.cpp
    lan_car.cpp
    lan_race.cpp
    depth_of_field.cpp
    motion_blur.cpp
    movie_player.cpp
    msg_box.cpp
    music_player.cpp
    music_tags.cpp
    sound_replacements.cpp
    options_screens.cpp
    panic_marks.cpp
    pause_menu.cpp
    pixel_font.cpp
    prompt_pictures.cpp
    puddle_mirror.cpp
    race_opening.cpp
    race_screen.cpp
    race_setup.cpp
    attract_race.cpp
    race_sound.cpp
    race_speech.cpp
    replay_screen.cpp
    route_preview.cpp
    city_map_view.cpp
    mods_screen.cpp
    soundtrack_screen.cpp
    streamed_sound.cpp
    target_limits.cpp
    text_font.cpp
    track_effects.cpp
    touch_icons.cpp
    touch_keys.cpp
    touch_looks.cpp
    free_roam_city.cpp
    track_session.cpp
    screen_fade.cpp
    showroom_view.cpp
    test_drive_view.cpp
    turntable_view.cpp
    ui_keys.cpp
)
# Engstrom's own font and the error screen's texts, compiled in: the screen
# that tells files are missing needs none (cmake/EmbedFile.cmake).
function(engstrom_embed file name)
    set(out ${CMAKE_CURRENT_BINARY_DIR}/embedded_${name}.cpp)
    add_custom_command(OUTPUT ${out}
        COMMAND ${CMAKE_COMMAND} -DIN=${file} -DOUT=${out} -DNAME=${name} -DNAMESPACE=play::embedded
                -P ${PROJECT_SOURCE_DIR}/cmake/EmbedFile.cmake
        DEPENDS ${file} ${PROJECT_SOURCE_DIR}/cmake/EmbedFile.cmake
        COMMENT "Embedding ${file}"
        VERBATIM)
    target_sources(engstrom_play PRIVATE ${out})
endfunction()
engstrom_embed(${PROJECT_SOURCE_DIR}/data/fonts/NotoSans-Regular.ttf notoSans)
engstrom_embed(${PROJECT_SOURCE_DIR}/data/error-screen.toml errorScreenTexts)

target_link_libraries(engstrom_play PUBLIC engstrom_scene engstrom_game engstrom_input engstrom_audio engstrom_platform engstrom_frontend engstrom_video engstrom_net)
target_link_libraries(engstrom_play PRIVATE stb_truetype)
target_compile_options(engstrom_play PRIVATE ${ENGSTROM_WARNINGS})
