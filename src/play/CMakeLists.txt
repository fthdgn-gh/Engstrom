# The race as it is played and shown: the session driven by the player's
# input or a replay, the cars and the track's effects, the race's sound, its
# screens (HUD, finish, results, replay). Shared by the game and the viewer.

add_library(engstrom_play STATIC
    car_visuals.cpp
    controls_preset.cpp
    controls_screen.cpp
    music_player.cpp
    soundtrack_screen.cpp
    exposure.cpp
    front_end_audio.cpp
    front_end_window.cpp
    game_folder.cpp
    game_install.cpp
    hud.cpp
    motion_blur.cpp
    movie_player.cpp
    msg_box.cpp
    options_screens.cpp
    panic_marks.cpp
    pause_menu.cpp
    pixel_font.cpp
    prompt_pictures.cpp
    puddle_mirror.cpp
    race_opening.cpp
    race_screen.cpp
    race_setup.cpp
    race_sound.cpp
    replay_screen.cpp
    route_preview.cpp
    track_effects.cpp
    track_session.cpp
    turntable_view.cpp
    ui_keys.cpp
)
target_link_libraries(engstrom_play PUBLIC engstrom_scene engstrom_game engstrom_input engstrom_audio engstrom_platform engstrom_frontend engstrom_video)
target_compile_options(engstrom_play PRIVATE ${ENGSTROM_WARNINGS})
