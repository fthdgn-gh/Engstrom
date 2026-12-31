# The game itself: the front end, then the races (docs/port/frontend.md).
set(engstrom_sources
    main.cpp
    front_end.cpp
    menu_stats.cpp
    arcade_screens.cpp
    series_picture.cpp
    career_after_race.cpp
    career_bet_scene.cpp
    career_calendar.cpp
    career_car_menu.cpp
    career_car_spec.cpp
    career_dealer.cpp
    career_host_screens.cpp
    career_info_screens.cpp
    career_paint_shop.cpp
    career_parts_shop.cpp
    career_styling_shop.cpp
    career_phone_screens.cpp
    career_tuning_shop.cpp
    career_dyno_screen.cpp
    career_test_drive_scene.cpp
    front_end_engine.cpp
    career_event_screens.cpp
    career_flyby.cpp
    career_flyer.cpp
    career_gridwalk.cpp
    career_advice_screen.cpp
    career_scheme_screen.cpp
    career_screens.cpp
    career_text.cpp
    custom_screens.cpp
    custom_split_car.cpp
    extras_screens.cpp
    lan_game.cpp
    lan_screens.cpp
    online_career_screens.cpp
    online_career_setup.cpp
    online_screens.cpp
    scoreboard_screen.cpp
    social_screens.cpp
    profile_screens.cpp
    profile_store.cpp
    settings_file.cpp
)
if(ANDROID)
    # Android: the library SDL's Java activity loads, libmain.so (android/,
    # docs/port/android.md).
    add_library(engstrom SHARED ${engstrom_sources})
    set_target_properties(engstrom PROPERTIES OUTPUT_NAME main)
else()
    add_executable(engstrom ${engstrom_sources})
endif()
# The testing options (--keys and the like) only in a developer build.
if(ENGSTROM_DEV_TOOLS)
    target_sources(engstrom PRIVATE key_script.cpp)
    target_compile_definitions(engstrom PRIVATE ENGSTROM_DEV_TOOLS=1)
endif()
target_link_libraries(engstrom PRIVATE engstrom_play engstrom_frontend engstrom_scene engstrom_game engstrom_input
                                       engstrom_platform engstrom_gfx engstrom_audio_output)
target_compile_options(engstrom PRIVATE ${ENGSTROM_WARNINGS})
# The version, for the log's first line (CMakeLists.txt at the top).
target_compile_definitions(engstrom PRIVATE ENGSTROM_VERSION="${PROJECT_VERSION}")

# On the PS5 the link makes the title (cmake/ps5/ps5.cmake); on the PS Vita
# a VPK carrying config/, data/ and licenses/ (cmake/vita/vita.cmake); on the Switch 2
# an NRO with them in its romfs (cmake/switch2/switch2.cmake).
if(PS5)
    engstrom_ps5_title(engstrom)
elseif(VITA)
    # The bubble and the LiveArea (cmake/vita/sce_sys, made by tools/make_branding.py).
    set(_sce_sys "${PROJECT_SOURCE_DIR}/cmake/vita/sce_sys")
    engstrom_vita_vpk(engstrom ENGS00001 "Engstrom" FOLDERS config data licenses
                      FILES "${PROJECT_SOURCE_DIR}/docs/branding/icon.png" data/icon.png
                            "${_sce_sys}/icon0.png" sce_sys/icon0.png
                            "${_sce_sys}/livearea/contents/bg.png" sce_sys/livearea/contents/bg.png
                            "${_sce_sys}/livearea/contents/startup.png" sce_sys/livearea/contents/startup.png
                            "${_sce_sys}/livearea/contents/template.xml" sce_sys/livearea/contents/template.xml)
elseif(NINTENDO_SWITCH2)
    engstrom_switch2_nro(engstrom "Engstrom" "Fatih Doğan" FOLDERS config data
                         FILES "${PROJECT_SOURCE_DIR}/docs/branding/icon.png" data/icon.png)
endif()

# Its icon (docs/branding/, made by tools/make_branding.py): a resource in
# the Windows executable; on macOS the game is an app bundle with the .icns;
# on iOS an app bundle too (docs/port/ios.md), its Info.plist and icons from
# cmake/ios/.
if(IOS)
    file(GLOB _ios_icons "${PROJECT_SOURCE_DIR}/cmake/ios/AppIcon*.png")
    target_sources(engstrom PRIVATE ${_ios_icons})
    set_source_files_properties(${_ios_icons} PROPERTIES MACOSX_PACKAGE_LOCATION .)
    set_target_properties(engstrom PROPERTIES
        MACOSX_BUNDLE TRUE
        OUTPUT_NAME Engstrom
        MACOSX_BUNDLE_INFO_PLIST "${PROJECT_SOURCE_DIR}/cmake/ios/Info.plist.in"
        MACOSX_BUNDLE_BUNDLE_NAME Engstrom
        # As Android's application ID: the stores' name for the game.
        MACOSX_BUNDLE_GUI_IDENTIFIER com.fthdgn.engstrom
        MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
        MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
        XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2")
elseif(WIN32)
    enable_language(RC)
    set(ENGSTROM_ICON_ICO "${PROJECT_SOURCE_DIR}/docs/branding/icon.ico")
    configure_file(engstrom.rc.in ${CMAKE_CURRENT_BINARY_DIR}/engstrom.rc @ONLY)
    target_sources(engstrom PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/engstrom.rc)
elseif(APPLE)
    set(_icns "${PROJECT_SOURCE_DIR}/docs/branding/icon.icns")
    target_sources(engstrom PRIVATE ${_icns})
    set_source_files_properties(${_icns} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(engstrom PROPERTIES
        MACOSX_BUNDLE TRUE
        OUTPUT_NAME Engstrom
        MACOSX_BUNDLE_BUNDLE_NAME Engstrom
        MACOSX_BUNDLE_GUI_IDENTIFIER org.engstrom.Engstrom
        MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
        MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
        MACOSX_BUNDLE_ICON_FILE icon.icns)
endif()

# The port's config files (config/ at the top of the repository) and its
# own pictures (data/: the pads' prompt pictures, the window's icon) where
# the game looks for them, its program folder (platform::executableFolder,
# SDL's base path): next to the executable, but in a macOS app bundle its
# Contents/Resources (Contents/MacOS is for code only); an iOS bundle is
# flat, everything at its top.
if(IOS)
    set(_port_files "$<TARGET_BUNDLE_DIR:engstrom>")
elseif(APPLE)
    set(_port_files "$<TARGET_BUNDLE_CONTENT_DIR:engstrom>/Resources")
else()
    set(_port_files "$<TARGET_FILE_DIR:engstrom>")
endif()
# Copied on every build, not only when the program links: a change to
# config/ or data/ alone reaches it too. The libraries' licences go with
# them, for the downloads (licenses/README.md).
file(GLOB _licences CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/licenses/*.txt")
add_custom_target(engstrom_port_files ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROJECT_SOURCE_DIR}/config ${_port_files}/config
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROJECT_SOURCE_DIR}/data ${_port_files}/data
    COMMAND ${CMAKE_COMMAND} -E copy ${PROJECT_SOURCE_DIR}/docs/branding/icon.png ${_port_files}/data/icon.png
    COMMAND ${CMAKE_COMMAND} -E make_directory ${_port_files}/licenses
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_licences} ${_port_files}/licenses
    COMMENT "Copying the port's config, data and licences next to engstrom")
add_dependencies(engstrom_port_files engstrom)
