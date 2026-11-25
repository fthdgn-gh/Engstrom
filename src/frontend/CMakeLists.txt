# The front end's behaviour: moving between windows, menus, input,
# transitions, the flow file (docs/port/frontend.md). Pure logic: no
# drawing, no devices, so it is tested on its own.

add_library(engstrom_frontend STATIC
    flow.cpp
    menu.cpp
    navigator.cpp
    transition.cpp
    ui_input.cpp
    ui_sounds.cpp
)
target_link_libraries(engstrom_frontend PUBLIC engstrom_core)
target_compile_options(engstrom_frontend PRIVATE ${ENGSTROM_WARNINGS})
