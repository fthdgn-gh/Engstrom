# Unit tests that need no game files (but the last). Run with: ctest --test-dir build

add_executable(input_test input_test.cpp)
target_link_libraries(input_test PRIVATE engstrom_input)
target_compile_options(input_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME input COMMAND input_test)

add_executable(touch_driving_test touch_driving_test.cpp)
target_link_libraries(touch_driving_test PRIVATE engstrom_input)
target_compile_options(touch_driving_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME touch_driving COMMAND touch_driving_test)

add_executable(touch_icons_test touch_icons_test.cpp)
target_link_libraries(touch_icons_test PRIVATE engstrom_play)
target_compile_definitions(touch_icons_test PRIVATE ENGSTROM_CONFIG_DIR="${PROJECT_SOURCE_DIR}/config")
target_compile_options(touch_icons_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME touch_icons COMMAND touch_icons_test)

add_executable(truetype_font_test truetype_font_test.cpp)
target_link_libraries(truetype_font_test PRIVATE engstrom_assets)
target_compile_definitions(truetype_font_test PRIVATE ENGSTROM_FONT_FILE="${PROJECT_SOURCE_DIR}/data/fonts/NotoSans-Regular.ttf")
target_compile_options(truetype_font_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME truetype_font COMMAND truetype_font_test)

add_executable(tyre_test tyre_test.cpp)
target_link_libraries(tyre_test PRIVATE engstrom_physics)
target_compile_options(tyre_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME tyre COMMAND tyre_test)

add_executable(collision_test collision_test.cpp)
target_link_libraries(collision_test PRIVATE engstrom_physics)
target_compile_options(collision_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME collision COMMAND collision_test)

add_executable(body_collision_test body_collision_test.cpp)
target_link_libraries(body_collision_test PRIVATE engstrom_physics)
target_compile_options(body_collision_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME body_collision COMMAND body_collision_test)

add_executable(vehicle_test vehicle_test.cpp)
target_link_libraries(vehicle_test PRIVATE engstrom_game)
target_compile_options(vehicle_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME vehicle COMMAND vehicle_test)

add_executable(race_test race_test.cpp)
target_link_libraries(race_test PRIVATE engstrom_game)
target_compile_options(race_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME race COMMAND race_test)

add_executable(track_files_test track_files_test.cpp)
target_link_libraries(track_files_test PRIVATE engstrom_assets)
target_compile_options(track_files_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME track_files COMMAND track_files_test)

add_executable(city_layout_test city_layout_test.cpp)
target_link_libraries(city_layout_test PRIVATE engstrom_assets)
target_compile_definitions(city_layout_test PRIVATE ENGSTROM_CONFIG_DIR="${PROJECT_SOURCE_DIR}/config")
target_compile_options(city_layout_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME city_layout COMMAND city_layout_test)

add_executable(audio_test audio_test.cpp)
target_link_libraries(audio_test PRIVATE engstrom_audio engstrom_assets)
target_compile_options(audio_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME audio COMMAND audio_test)

add_executable(layers_test layers_test.cpp)
target_link_libraries(layers_test PRIVATE engstrom_game)
target_compile_options(layers_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME layers COMMAND layers_test)

add_executable(sound_files_test sound_files_test.cpp)
target_link_libraries(sound_files_test PRIVATE engstrom_core)
target_compile_options(sound_files_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME sound_files COMMAND sound_files_test)

add_executable(mod_list_test mod_list_test.cpp)
target_link_libraries(mod_list_test PRIVATE engstrom_frontend)
target_compile_options(mod_list_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME mod_list COMMAND mod_list_test)

add_executable(zip_test zip_test.cpp)
target_link_libraries(zip_test PRIVATE engstrom_core)
target_compile_options(zip_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME zip COMMAND zip_test)

add_executable(zip_mod_test zip_mod_test.cpp)
target_link_libraries(zip_mod_test PRIVATE engstrom_core)
target_compile_options(zip_mod_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME zip_mod COMMAND zip_mod_test)

add_executable(net_test net_test.cpp)
target_link_libraries(net_test PRIVATE engstrom_net)
target_compile_options(net_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME net COMMAND net_test ${PROJECT_SOURCE_DIR}/data/certs/cacert.pem)

add_executable(lan_test lan_test.cpp)
target_link_libraries(lan_test PRIVATE engstrom_net)
target_compile_options(lan_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME lan COMMAND lan_test)

add_executable(tcp_stream_test tcp_stream_test.cpp)
target_link_libraries(tcp_stream_test PRIVATE engstrom_net)
if(WIN32)
    target_link_libraries(tcp_stream_test PRIVATE ws2_32)
endif()
target_compile_options(tcp_stream_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME tcp_stream COMMAND tcp_stream_test)

add_executable(online_test online_test.cpp)
target_link_libraries(online_test PRIVATE engstrom_net)
target_compile_options(online_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME online COMMAND online_test)

add_executable(lan_session_test lan_session_test.cpp)
target_link_libraries(lan_session_test PRIVATE engstrom_net)
target_compile_options(lan_session_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME lan_session COMMAND lan_session_test)

add_executable(lan_car_test lan_car_test.cpp)
target_link_libraries(lan_car_test PRIVATE engstrom_play)
target_compile_options(lan_car_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME lan_car COMMAND lan_car_test)

add_executable(mod_installer_test mod_installer_test.cpp)
target_link_libraries(mod_installer_test PRIVATE engstrom_net)
target_compile_options(mod_installer_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME mod_installer COMMAND mod_installer_test)

add_executable(effects_test effects_test.cpp)
target_link_libraries(effects_test PRIVATE engstrom_game engstrom_scene)
target_compile_options(effects_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME effects COMMAND effects_test)

add_executable(byte_map_test byte_map_test.cpp)
target_link_libraries(byte_map_test PRIVATE engstrom_assets)
target_compile_options(byte_map_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME byte_map COMMAND byte_map_test)

add_executable(damage_test damage_test.cpp)
target_link_libraries(damage_test PRIVATE engstrom_game)
target_compile_options(damage_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME damage COMMAND damage_test)

add_executable(ghost_test ghost_test.cpp)
target_link_libraries(ghost_test PRIVATE engstrom_game)
target_compile_options(ghost_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME ghost COMMAND ghost_test)

add_executable(replay_file_test replay_file_test.cpp)
target_link_libraries(replay_file_test PRIVATE engstrom_game)
target_compile_options(replay_file_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME replay_file COMMAND replay_file_test)

add_executable(movers_test movers_test.cpp)
target_link_libraries(movers_test PRIVATE engstrom_scene)
target_compile_options(movers_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME movers COMMAND movers_test)

add_executable(show_off_test show_off_test.cpp)
target_link_libraries(show_off_test PRIVATE engstrom_game)
target_compile_options(show_off_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME show_off COMMAND show_off_test)

add_executable(frontend_test frontend_test.cpp)
target_link_libraries(frontend_test PRIVATE engstrom_frontend)
target_compile_definitions(frontend_test PRIVATE ENGSTROM_CONFIG_DIR="${PROJECT_SOURCE_DIR}/config")
target_compile_options(frontend_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME frontend COMMAND frontend_test)

add_executable(exposure_test exposure_test.cpp)
target_link_libraries(exposure_test PRIVATE engstrom_play)
target_compile_options(exposure_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME exposure COMMAND exposure_test)

add_executable(depth_of_field_test depth_of_field_test.cpp)
target_link_libraries(depth_of_field_test PRIVATE engstrom_play)
target_compile_options(depth_of_field_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME depth_of_field COMMAND depth_of_field_test)

add_executable(options_test options_test.cpp)
target_link_libraries(options_test PRIVATE engstrom_game)
target_compile_options(options_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME options COMMAND options_test)

add_executable(config_test config_test.cpp)
target_link_libraries(config_test PRIVATE engstrom_game engstrom_input)
target_compile_definitions(config_test PRIVATE ENGSTROM_CONFIG_DIR="${PROJECT_SOURCE_DIR}/config")
target_compile_options(config_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME config COMMAND config_test)

add_executable(arcade_test arcade_test.cpp)
target_link_libraries(arcade_test PRIVATE engstrom_game)
target_compile_options(arcade_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME arcade COMMAND arcade_test)

add_executable(block_decode_test block_decode_test.cpp)
target_link_libraries(block_decode_test PRIVATE engstrom_gfx)
target_compile_options(block_decode_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME block_decode COMMAND block_decode_test)

add_executable(career_test career_test.cpp)
target_link_libraries(career_test PRIVATE engstrom_game)
target_compile_definitions(career_test PRIVATE ENGSTROM_CONFIG_DIR="${PROJECT_SOURCE_DIR}/config")
target_compile_options(career_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME career COMMAND career_test)

add_executable(error_screen_test error_screen_test.cpp)
target_link_libraries(error_screen_test PRIVATE engstrom_play)
target_compile_options(error_screen_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME error_screen COMMAND error_screen_test)

add_executable(player_controls_test player_controls_test.cpp)
target_link_libraries(player_controls_test PRIVATE engstrom_play)
target_compile_options(player_controls_test PRIVATE ${ENGSTROM_WARNINGS})
target_compile_definitions(player_controls_test PRIVATE ENGSTROM_CONFIG_DIR="${PROJECT_SOURCE_DIR}/config")
add_test(NAME player_controls COMMAND player_controls_test)

add_executable(lamp_grid_test lamp_grid_test.cpp)
target_link_libraries(lamp_grid_test PRIVATE engstrom_game)
target_compile_options(lamp_grid_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME lamp_grid COMMAND lamp_grid_test)

add_executable(car_tools_test car_tools_test.cpp)
target_link_libraries(car_tools_test PRIVATE engstrom_assets)
target_compile_options(car_tools_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME car_tools COMMAND car_tools_test)

add_executable(added_cars_test added_cars_test.cpp)
target_link_libraries(added_cars_test PRIVATE engstrom_game)
target_compile_options(added_cars_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME added_cars COMMAND added_cars_test)

add_executable(car_package_test car_package_test.cpp)
target_link_libraries(car_package_test PRIVATE engstrom_assets)
target_compile_definitions(car_package_test PRIVATE ENGSTROM_CONFIG_DIR="${PROJECT_SOURCE_DIR}/config")
target_compile_options(car_package_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME car_package COMMAND car_package_test)

# The recorded races against their baselines (tests/replays, replaycheck).
# They need the game's files, so they run only when a Juiced folder is given
# (-DENGSTROM_GAME_DIR=<folder>); a baseline matches exactly only on the
# build and machine that wrote it.
set(ENGSTROM_GAME_DIR "" CACHE PATH "A Juiced install, for the tests that need the game's files")
if(ENGSTROM_GAME_DIR AND TARGET replaycheck)
    add_test(NAME replays COMMAND replaycheck "${ENGSTROM_GAME_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/replays")
endif()

add_executable(district_test district_test.cpp)
target_link_libraries(district_test PRIVATE engstrom_assets)
target_compile_options(district_test PRIVATE ${ENGSTROM_WARNINGS})
add_test(NAME district COMMAND district_test)
