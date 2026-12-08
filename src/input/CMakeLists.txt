# Game input: the game's actions over the platform's devices.

add_library(engstrom_input STATIC
    actions.cpp
    controls.cpp
    controls_section.cpp
    prompt_device.cpp
    split_seats.cpp
    touch_driving.cpp
    touch_gestures.cpp
)
target_link_libraries(engstrom_input PUBLIC engstrom_core engstrom_platform)
target_compile_options(engstrom_input PRIVATE ${ENGSTROM_WARNINGS})
