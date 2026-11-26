#pragma once

// The UI action map as the front end's keys (frontend::UiKeys): directions
// while held (frontend::UiInput repeats them), buttons on the frame their
// press starts. Used by the front end and by the menus of a race.

#include "frontend/ui_input.h"
#include "input/actions.h"

#include <array>

namespace play {

class UiKeyReader {
public:
    frontend::UiKeys read(const input::Actions& ui);
    // The buttons down now count only once let go and pressed again (a
    // menu that opens on a press does not take that press).
    void holdAll(const input::Actions& ui);

private:
    static constexpr int kButtons = 10;  // START, SELECT, BACK, BACK2, SELECT2..SELECT7
    std::array<bool, kButtons> held_{};
};

} // namespace play
