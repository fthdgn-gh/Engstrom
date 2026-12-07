#pragma once

// A driver's own controls, as their profile keeps them: the Controls
// section of engstrom.dat (docs/formats/saves.md, "engstrom.dat"). The
// preset the CONTROLS page was left on and, when the driver has made them,
// the CUSTOM bindings laid over the game's (input::applyUserControls).
// Controls are kept by name (KEY_A, GAMEPAD_A), so a profile reads the
// same on every system and build.

#include "input/controls.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace input {

struct ControlsChoice {
    std::string preset;  // classic, modern, custom, ... (play::controlsPresets)
    bool hasCustom = false;
    std::vector<ActionMap> custom;  // CUSTOM's bindings (with hasCustom)
    // HOLD BRAKE TO REVERSE as the page left it; none: the preset's.
    std::optional<bool> brakeReverses;
};

// 2 adds HOLD BRAKE TO REVERSE; 1 is still read.
inline constexpr uint32_t kControlsSectionVersion = 2;

std::vector<uint8_t> writeControlsSection(const ControlsChoice& choice);
// None when the bytes are not a section this build reads (too short, or a
// later version).
std::optional<ControlsChoice> parseControlsSection(const std::vector<uint8_t>& data);

} // namespace input
