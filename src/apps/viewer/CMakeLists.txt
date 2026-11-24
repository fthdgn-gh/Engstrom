find_package(Threads REQUIRED)
add_executable(viewer
    main.cpp
    car_visuals.cpp
    collision_overlay.cpp
    frame_recorder.cpp
    hud.cpp
    options.cpp
    pixel_font.cpp
    puddle_mirror.cpp
    race_opening.cpp
    race_screen.cpp
    replay_screen.cpp
    race_sound.cpp
    startup.cpp
    motion_blur.cpp
    track_effects.cpp
)
target_link_libraries(viewer PRIVATE engstrom_scene engstrom_game engstrom_input engstrom_platform engstrom_gfx engstrom_audio_output
                                     Threads::Threads)
target_compile_options(viewer PRIVATE ${ENGSTROM_WARNINGS})

# The port's config files (config/ at the top of the repository) next to the executable.
add_custom_command(TARGET viewer POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROJECT_SOURCE_DIR}/config $<TARGET_FILE_DIR:viewer>/config)
