#pragma once

// The game's controls files (controls_dx9_*.txt, controls_xbox.txt in
// scripts.dat): named actions bound to keys, gamepad controls and joystick
// axes and buttons. Format: docs/formats/controls.md. The DirectInput
// action-mapping sections (Device ACTION_MAP) are skipped: the port reads
// devices through the platform layer instead.

#include "platform/platform.h"

#include <map>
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

// The dead zone a binding has when its file gives none.
constexpr float kDefaultDeadzone = 0.2f;

// A control (or a pair) bound to an action.
struct Binding {
    std::string action;
    bool analogue = false;  // ANALOGUE (a value) or DIGITAL (on / off)
    Control control;
    // Second control of a pair: control gives -1, control2 +1 (steering keys).
    Control control2;
    int sign = 0;  // +1 / -1: only that half of an axis (Sign POSITIVE / NEGATIVE); 0: all of it
    // Around centre the axis reads 0; the rest is rescaled so Saturation
    // reads 1 (the game's defaults: 0.2 and 1).
    float deadzone = kDefaultDeadzone;
    float saturation = 1.0f;
    bool oneShot = false;  // fires once per press
    float attack = 0.0f;   // keys driving an analogue action: rise per second (0: at once)
    float decay = 0.0f;    // ... and fall per second
    // A button with two uses (Engstrom's, for a lone Joy-Con's + / -): the
    // action fires once when the button has been held `hold` seconds, or
    // when it is let go within `tap` seconds of the press (0: not used).
    float hold = 0.0f;
    float tap = 0.0f;
};

struct ActionMap {
    std::string name;  // UI, DRIVER1, DEBUG, ...
    std::vector<Binding> bindings;
    // Actions a bindings file lists with no bindings (`ACTION = []`): laid
    // over the game's, they leave the action unbound (applyUserControls).
    std::vector<std::string> cleared;
};

// Parses a controls file. Controls the port cannot read (DirectInput
// semantics, mouse) are skipped; their names go to `unknown`, if given.
std::vector<ActionMap> parseControls(const std::string& text, std::vector<std::string>* unknown = nullptr);

// The control named as in the controls files: KEY_* (DirectInput key
// names), GAMEPAD_* (Xbox), AXIS_* and BUTTON_<n> (generic game devices).
Control parseControl(const std::string& name);
// The other way: a control's name in a controls file (empty: none).
std::string controlName(const Control& control);

// Maps written back in the files' syntax (what parseControls reads).
std::string writeControls(const std::vector<ActionMap>& maps);

// The port's own controls files (a preset's config/controls-<name>.toml,
// the user's controls.toml): the same bindings in TOML, a table per map and
// per action a list of bindings (docs/formats/controls.md, "Your own
// bindings"). Unknown controls go to `unknown`; anything else wrong throws
// core::ParseError.
std::vector<ActionMap> parseControlsToml(const std::string& text, const std::string& source,
                                         std::vector<std::string>* unknown = nullptr);
std::string writeControlsToml(const std::vector<ActionMap>& maps);
// Either syntax by `source`'s name: TOML for a .toml file, else the game's.
std::vector<ActionMap> parseControlsFile(const std::string& text, const std::string& source,
                                         std::vector<std::string>* unknown = nullptr);

// The names the game gives its actions on screen, from a controls file's
// DirectInput sections (Control lines like DIKEYBOARD_LEFT 'Steer Left'): per
// action, the first Control's and Control2's names ('Steer Left', 'Steer
// Right'). The files are per language (controls_dx9_<language>.txt).
struct ActionLabel {
    std::string control, control2;
};
std::map<std::string, ActionLabel> parseActionLabels(const std::string& text);

// A control's name for the player: KEY_PGUP is PAGE UP; a pad's buttons are
// named after its family (A or CROSS); `sign` picks the half of an axis
// (LEFT STICK LEFT). Upper case, for the game's fonts.
std::string displayName(const Control& control, platform::GamepadFamily family, int sign = 0);

} // namespace input
