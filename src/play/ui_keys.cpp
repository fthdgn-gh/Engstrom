#include "play/ui_keys.h"

#include <string>

namespace play {

namespace {

const char* const kButtonNames[] = {"START",   "SELECT",  "BACK",    "BACK2",   "SELECT2",
                                    "SELECT3", "SELECT4", "SELECT5", "SELECT6", "SELECT7"};

bool down(const input::Actions& ui, const char* action) {
    return ui.value(action) >= 0.5f;
}

} // namespace

frontend::UiKeys UiKeyReader::read(const input::Actions& ui) {
    std::array<bool, kButtons> pressed{};
    for (int i = 0; i < kButtons; ++i) {
        const bool now = down(ui, kButtonNames[i]);
        pressed[size_t(i)] = now && !held_[size_t(i)];
        held_[size_t(i)] = now;
    }
    frontend::UiKeys k;
    k.left = down(ui, "LEFT");
    k.right = down(ui, "RIGHT");
    k.up = down(ui, "UP");
    k.down = down(ui, "DOWN");
    k.start = pressed[0];
    k.select = pressed[1];
    k.back = pressed[2] || pressed[3];
    for (size_t i = 0; i < k.extra.size(); ++i) k.extra[i] = pressed[4 + i];
    return k;
}

void UiKeyReader::holdAll(const input::Actions& ui) {
    for (int i = 0; i < kButtons; ++i) held_[size_t(i)] = down(ui, kButtonNames[i]);
}

} // namespace play
