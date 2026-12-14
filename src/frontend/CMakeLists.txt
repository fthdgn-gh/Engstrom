# The front end's behaviour: moving between windows, menus, input,
# transitions, the flow file (docs/port/frontend.md). Pure logic on the
# window files: no drawing, no devices, so it is tested on its own.

add_library(engstrom_frontend STATIC
    button_focus.cpp
    flow.cpp
    colour_chart.cpp
    menu.cpp
    mod_list.cpp
    navigator.cpp
    pointer_target.cpp
    transition.cpp
    ui_input.cpp
    ui_sounds.cpp
    window_menus.cpp
    window_transitions.cpp
)
target_link_libraries(engstrom_frontend PUBLIC engstrom_assets)
target_compile_options(engstrom_frontend PRIVATE ${ENGSTROM_WARNINGS})
