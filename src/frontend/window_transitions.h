#pragma once

// Every element's transition in one window (each element's `Transition`
// line; elements without one simply show): played when the window opens,
// reversed where the window's logic asks, completed at once by input
// (docs/formats/front-end.md, "Transitions" and "Input").

#include "assets/frontend/ui_window.h"
#include "frontend/transition.h"

#include <vector>

namespace frontend {

class WindowTransitions {
public:
    explicit WindowTransitions(const assets::UiWindow& window);

    void restart();    // the window opened (again)
    void startExit();  // the window's logic asks its elements to go out
    // Time passes for every element (they advance as they are drawn; the
    // caller draws every element each step).
    void advance(float seconds);
    void finish();  // input came while they ran: straight to the end

    bool running() const;   // any element still coming in or going out
    bool exitDone() const;  // every element that goes out has gone
    size_t size() const { return transitions_.size(); }
    // Element `index` (in the window's order) as it looks now.
    Transition::Look look(size_t index) const;

private:
    std::vector<Transition> transitions_;  // one per element; Still when it has none
};

} // namespace frontend
