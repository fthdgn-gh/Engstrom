# The game itself: the front end, then the races (docs/port/frontend.md).
add_executable(engstrom
    main.cpp
    front_end.cpp
    arcade_screens.cpp
    custom_screens.cpp
    extras_screens.cpp
    profile_screens.cpp
    profile_store.cpp
    settings_file.cpp
)
# The testing options (--keys and the like) only in a developer build.
if(ENGSTROM_DEV_TOOLS)
    target_sources(engstrom PRIVATE key_script.cpp)
    target_compile_definitions(engstrom PRIVATE ENGSTROM_DEV_TOOLS=1)
endif()
target_link_libraries(engstrom PRIVATE engstrom_play engstrom_frontend engstrom_scene engstrom_game engstrom_input
                                       engstrom_platform engstrom_gfx engstrom_audio_output)
target_compile_options(engstrom PRIVATE ${ENGSTROM_WARNINGS})

# The port's config files (config/ at the top of the repository) next to the executable.
add_custom_command(TARGET engstrom POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROJECT_SOURCE_DIR}/config $<TARGET_FILE_DIR:engstrom>/config)
# The port's own pictures (data/: the pads' prompt pictures) next to it too.
add_custom_command(TARGET engstrom POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROJECT_SOURCE_DIR}/data $<TARGET_FILE_DIR:engstrom>/data)
