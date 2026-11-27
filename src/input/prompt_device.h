#pragma once

// Which device the on-screen prompts show (docs/port/frontend.md,
// "Prompts"): the keyboard's keys, or a pad's buttons in its family's
// look. The last device used decides: a key switches to the keyboard, a
// pad's button or a stick pushed past half way to that pad. A machine with
// no keyboard starts on the pad.

#include "platform/platform.h"

#include <array>
#include <vector>

namespace input {

struct PromptDevice {
    bool pad = false;
    platform::GamepadFamily family = platform::GamepadFamily::Letters;

    bool operator==(const PromptDevice& o) const { return pad == o.pad && (!pad || family == o.family); }
    bool operator!=(const PromptDevice& o) const { return !(*this == o); }
};

class PromptDeviceTracker {
public:
    // One frame's devices; true when the prompts' device changed.
    bool update(const platform::Devices& devices);
    const PromptDevice& device() const { return device_; }

private:
    PromptDevice device_;
    bool first_ = true;
    std::array<bool, size_t(platform::Key::Count)> keys_{};
    std::vector<std::array<bool, size_t(platform::GamepadButton::Count)>> buttons_;
    std::vector<std::array<bool, size_t(platform::GamepadAxis::Count)>> axes_;  // past half way
};

} // namespace input
