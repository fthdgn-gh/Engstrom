#include "input/prompt_device.h"

#include <cmath>

namespace input {

bool PromptDeviceTracker::update(const platform::Devices& devices) {
    const PromptDevice before = device_;
    // The start: the pad when there is no keyboard and a pad is there.
    if (first_) {
        first_ = false;
        if (!devices.keyboard && !devices.gamepads.empty()) device_ = {true, devices.gamepads[0].family};
    }
    // A key newly down: the keyboard.
    bool keyPressed = false;
    for (size_t k = 0; k < keys_.size(); ++k) {
        keyPressed = keyPressed || (devices.keys[k] && !keys_[k]);
        keys_[k] = devices.keys[k];
    }
    if (keyPressed) device_.pad = false;
    // A pad's button newly down, or a stick or trigger newly past half way:
    // that pad.
    buttons_.resize(devices.gamepads.size());
    axes_.resize(devices.gamepads.size());
    for (size_t p = 0; p < devices.gamepads.size(); ++p) {
        const platform::Gamepad& pad = devices.gamepads[p];
        bool used = false;
        for (size_t b = 0; b < pad.buttons.size(); ++b) {
            used = used || (pad.buttons[b] && !buttons_[p][b]);
            buttons_[p][b] = pad.buttons[b];
        }
        for (size_t a = 0; a < pad.axes.size(); ++a) {
            const bool past = std::fabs(pad.axes[a]) > 0.5f;
            used = used || (past && !axes_[p][a]);
            axes_[p][a] = past;
        }
        if (used) device_ = {true, pad.family};
    }
    return device_ != before;
}

} // namespace input
