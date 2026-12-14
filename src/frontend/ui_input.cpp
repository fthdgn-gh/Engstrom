#include "frontend/ui_input.h"

#include <algorithm>

namespace frontend {

namespace {

constexpr float kFirstRepeat = 0.25f;  // a new direction, before it repeats
constexpr float kNextRepeat = 0.075f;  // the same direction again

} // namespace

UiKeys keysFor(const std::string& action) {
    UiKeys keys;
    keys.select = action == "SELECT";
    keys.start = action == "START";
    keys.back = action == "BACK" || action == "BACK2";
    keys.up = action == "UP", keys.down = action == "DOWN";
    keys.left = action == "LEFT", keys.right = action == "RIGHT";
    for (size_t i = 0; i < keys.extra.size(); ++i) keys.extra[i] = action == "SELECT" + std::to_string(i + 2);
    return keys;
}

UiCode UiInput::step(const UiKeys& keys, float seconds) {
    UiCode code = UiCode::None;
    // Directions, in the game's order of precedence: left, right, up, down.
    const UiCode held = keys.left    ? UiCode::Left
                        : keys.right ? UiCode::Right
                        : keys.up    ? UiCode::Up
                        : keys.down  ? UiCode::Down
                                     : UiCode::None;
    if (held == UiCode::None) {
        wait_ = 0.0f;
        last_ = UiCode::None;
    } else if (wait_ > 0.0f) {
        wait_ = std::clamp(wait_ - seconds, 0.0f, 1.0f);
    } else {
        code = held;
        wait_ = held == last_ ? kNextRepeat : kFirstRepeat;
        last_ = held;
    }
    // Buttons come after and replace a direction (the later ones win).
    if (keys.start) code = UiCode::Select;
    if (keys.select) code = UiCode::Select;
    if (keys.back) code = UiCode::Back;
    for (size_t i = 0; i < keys.extra.size(); ++i) {
        if (keys.extra[i]) code = UiCode(int(UiCode::Select2) + int(i));
    }
    return code;
}

} // namespace frontend
