#pragma once

// The game's controls files (controls_dx9_*.txt, controls_xbox.txt in
// scripts.dat): named actions bound to keys, gamepad controls and joystick
// axes and buttons. Format: docs/formats/controls.md. The DirectInput
// action-mapping sections (Device ACTION_MAP) are skipped: the port reads
// devices through the platform layer instead.

#include "platform/platform.h"

#include <string>
#include <vector>

namespace input {

// One physical control.
struct Control {
    enum class Kind { None, Key, GamepadAxis, GamepadButton, JoystickAxis, JoystickButton };
    Kind kind = Kind::None;
    int index = 0;  // platform::Key, GamepadAxis, GamepadButton, or a joystick axis / button number
    bool valid() const { return kind != Kind::None; }
};

// A control (or a pair) bound to an action.
struct Binding {
    std::string action;
    bool analogue = false;  // ANALOGUE (a value) or DIGITAL (on / off)
    Control control;
    // Second control of a pair: control gives -1, control2 +1 (steering keys).
    Control control2;
    int sign = 0;  // +1 / -1: only that half of an axis (Sign POSITIVE / NEGATIVE); 0: all of it
    float deadzone = 0.0f;
    bool oneShot = false;  // fires once per press
    float attack = 0.0f;   // keys driving an analogue action: rise per second (0: at once)
    float decay = 0.0f;    // ... and fall per second
};

struct ActionMap {
    std::string name;  // UI, DRIVER1, DEBUG, ...
    std::vector<Binding> bindings;
};

// Parses a controls file. Controls the port cannot read (DirectInput
// semantics, mouse) are skipped; their names go to `unknown`, if given.
std::vector<ActionMap> parseControls(const std::string& text, std::vector<std::string>* unknown = nullptr);

// The control named as in the controls files: KEY_* (DirectInput key
// names), GAMEPAD_* (Xbox), AXIS_* and BUTTON_<n> (generic game devices).
Control parseControl(const std::string& name);

} // namespace input
