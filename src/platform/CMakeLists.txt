# Platform backend, selected with ENGSTROM_PLATFORM (docs/port/architecture.md).

if(ENGSTROM_PLATFORM STREQUAL "sdl3")
    add_library(engstrom_platform STATIC settings_folder.cpp sdl3/platform_sdl3.cpp sdl3/switch_controllers.cpp)
    target_link_libraries(engstrom_platform PUBLIC SDL3::SDL3 engstrom_core)
    if(ANDROID)
        target_sources(engstrom_platform PRIVATE sdl3/android_files.cpp sdl3/android_picked_folder.cpp)
    elseif(IOS)
        # The folder picker (UIKit, Objective-C++ with ARC; the language
        # enabled at the top, CMakeLists.txt).
        # and a window let go cleanly.
        target_sources(engstrom_platform PRIVATE sdl3/ios_picked_folder.mm sdl3/ios_window.mm)
        set_source_files_properties(sdl3/ios_picked_folder.mm sdl3/ios_window.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
        target_link_libraries(engstrom_platform PRIVATE "-framework Foundation" "-framework UIKit"
                                                        "-framework UniformTypeIdentifiers")
    elseif(APPLE)
        # macOS: the folder dialog (SDL's).
        target_sources(engstrom_platform PRIVATE sdl3/macos_picked_folder.cpp)
    endif()
else()
    message(FATAL_ERROR "Unknown ENGSTROM_PLATFORM '${ENGSTROM_PLATFORM}'")
endif()

target_include_directories(engstrom_platform PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_compile_definitions(engstrom_platform PRIVATE ENGSTROM_TARGET_NAME="${ENGSTROM_TARGET}")  # platform::target
if(VITA)
    target_link_libraries(engstrom_platform PRIVATE ScePower_stub)  # the clocks
    # The heap's size depends on the graphics backend (platform_sdl3.cpp).
    target_compile_definitions(engstrom_platform PRIVATE ENGSTROM_GFX_VITAGL=$<STREQUAL:${ENGSTROM_GFX},vitagl>)
endif()
target_compile_options(engstrom_platform PRIVATE ${ENGSTROM_WARNINGS})
