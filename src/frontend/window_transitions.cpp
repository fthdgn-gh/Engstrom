#include "frontend/window_transitions.h"

#include "core/text.h"

#include <cstdlib>

namespace frontend {

namespace {

float number(const assets::UiProperty& p, size_t i) {
    return i < p.values.size() ? std::strtof(p.values[i].c_str(), nullptr) : 0.0f;
}

} // namespace

WindowTransitions::WindowTransitions(const assets::UiWindow& window) {
    for (const assets::UiElement& e : window.elements) {
        const assets::UiProperty* t = e.find("Transition");
        if (!t || t->values.empty()) {
            transitions_.emplace_back();
            continue;
        }
        // Transition <effect> <duration> <delay> [LOOP]; missing numbers are 0.
        bool loop = false;
        for (size_t i = 3; i < t->values.size(); ++i) loop = loop || core::toUpper(t->values[i]) == "LOOP";
        transitions_.emplace_back(Transition::effectNamed(t->values[0]), number(*t, 1), number(*t, 2), loop);
    }
}

void WindowTransitions::restart() {
    for (Transition& t : transitions_) t.restart();
}

void WindowTransitions::startExit() {
    for (Transition& t : transitions_) t.startExit();
}

void WindowTransitions::advance(float seconds) {
    for (Transition& t : transitions_) t.advance(seconds);
}

void WindowTransitions::finish() {
    for (Transition& t : transitions_) t.finish();
}

bool WindowTransitions::running() const {
    for (const Transition& t : transitions_) {
        if (t.running()) return true;
    }
    return false;
}

bool WindowTransitions::exitDone() const {
    for (const Transition& t : transitions_) {
        if (t.exiting() && t.running()) return false;
    }
    return true;
}

Transition::Look WindowTransitions::look(size_t index) const {
    return index < transitions_.size() ? transitions_[index].look() : Transition::Look{};
}

} // namespace frontend
