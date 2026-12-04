#pragma once

// The advice screen (`cmsadvice`; docs/formats/career.md, "Advice"): the
// advice's text, title and tip, its crew's logo and leader, FOLLOW ADVICE
// and IGNORE ADVICE.

#include "frontend/button_focus.h"
#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/career/career.h"
#include "play/front_end_window.h"

#include <memory>
#include <string>
#include <vector>

namespace engstrom {

class CareerAdviceScreen {
public:
    explicit CareerAdviceScreen(const std::vector<std::string>& strings) : strings_(strings) {}

    void open(play::FrontEndWindow& w, game::career::Career& career);
    // True when the player has answered (the screen closes).
    bool step(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);

private:
    std::string line(int n) const;

    const std::vector<std::string>& strings_;
    game::career::Career* career_ = nullptr;
    std::unique_ptr<frontend::ButtonFocus> focus_;
};

} // namespace engstrom
