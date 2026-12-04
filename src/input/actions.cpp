#include "input/actions.h"

#include "core/game_files.h"
#include "core/log.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

namespace input {

namespace {

// A control's raw reading for a seat: keys and buttons 0 or 1; stick and
// wheel axes -1..1; triggers 0..1. Devices not in the seat read 0.
// `menus`: the UI map's (menuButton).
float read(const Control& c, const platform::Devices& d, const Seat& seat, bool menus) {
    const platform::Gamepad* pad =
        seat.gamepad >= 0 && size_t(seat.gamepad) < d.gamepads.size() ? &d.gamepads[size_t(seat.gamepad)] : nullptr;
    switch (c.kind) {
        case Control::Kind::Key:
            return seat.keyboard && d.keys[size_t(c.index)] ? 1.0f : 0.0f;
        case Control::Kind::GamepadAxis:
            return pad ? pad->axes[size_t(c.index)] : 0.0f;
        case Control::Kind::GamepadButton: {
            if (!pad) return 0.0f;
            const auto button = platform::GamepadButton(c.index);
            return pad->buttons[size_t(menus ? menuButton(button, pad->family) : button)] ? 1.0f : 0.0f;
        }
        case Control::Kind::JoystickAxis:
            if (!seat.joysticks) return 0.0f;
            for (const platform::Joystick& j : d.joysticks) {
                if (size_t(c.index) < j.axes.size()) return j.axes[size_t(c.index)];
            }
            return 0.0f;
        case Control::Kind::JoystickButton:
            if (!seat.joysticks) return 0.0f;
            for (const platform::Joystick& j : d.joysticks) {
                if (size_t(c.index) < j.buttons.size()) return j.buttons[size_t(c.index)] ? 1.0f : 0.0f;
            }
            return 0.0f;
        default:
            return 0.0f;
    }
}

// A pad's stick bound with no dead zone of its own gets the rest dead zone
// pads are made for (the XInput ones: 7849 and 8689 of 32767), as the PC
// game had through DirectInput's device dead zone: a stick resting a little
// off centre reads 0 (docs/formats/controls.md, "Dead zones").
float restDeadzone(const Control& c) {
    if (c.kind != Control::Kind::GamepadAxis) return 0.0f;
    switch (platform::GamepadAxis(c.index)) {
        case platform::GamepadAxis::LeftX:
        case platform::GamepadAxis::LeftY:
            return 7849.0f / 32767.0f;
        case platform::GamepadAxis::RightX:
        case platform::GamepadAxis::RightY:
            return 8689.0f / 32767.0f;
        default:
            return 0.0f;  // the triggers rest at 0
    }
}

// The binding's value before smoothing: a pair gives control2 - control;
// a signed binding only its half of the axis, made positive; then the
// deadzone is cut out and the rest rescaled to keep the full range.
float evaluate(const Binding& b, const platform::Devices& d, const Seat& seat, bool menus) {
    float v = b.control2.valid() ? read(b.control2, d, seat, menus) - read(b.control, d, seat, menus)
                                 : read(b.control, d, seat, menus);
    if (b.sign > 0) v = std::max(0.0f, v);
    if (b.sign < 0) v = std::max(0.0f, -v);
    const float deadzone = b.deadzone > 0.0f ? b.deadzone : restDeadzone(b.control);
    const float magnitude = std::fabs(v);
    if (magnitude <= deadzone) return 0.0f;
    if (deadzone > 0.0f && deadzone < 1.0f) v = std::copysign((magnitude - deadzone) / (1.0f - deadzone), v);
    return std::clamp(v, -1.0f, 1.0f);
}

// Moves `current` towards `target`: up (away from 0) by `attack` per second,
// back by `decay` per second (the game's keyboard steering).
float ramp(float current, float target, const Binding& b, double seconds) {
    if (b.attack <= 0.0f && b.decay <= 0.0f) return target;
    const bool rising = std::fabs(target) > std::fabs(current) && (target * current >= 0.0f);
    const float rate = rising ? b.attack : b.decay;
    if (rate <= 0.0f) return target;
    const float step = float(rate * seconds);
    return current < target ? std::min(target, current + step) : std::max(target, current - step);
}

} // namespace

platform::GamepadButton menuButton(platform::GamepadButton button, platform::GamepadFamily family) {
    using B = platform::GamepadButton;
    if (family != platform::GamepadFamily::LettersMirrored) return button;
    return button == B::South ? B::East : button == B::East ? B::South : button;
}

Actions::Actions(const std::vector<ActionMap>& maps, const std::string& mapName, Seat seat)
    : seat_(seat), menus_(mapName == "UI") {
    for (const ActionMap& m : maps) {
        if (m.name != mapName) continue;
        for (const Binding& b : m.bindings) {
            bindings_.push_back({b});
            states_[b.action];
        }
    }
}

void Actions::update(const platform::Devices& devices, double seconds) {
    for (auto& [name, s] : states_) {
        s.wasHeld = s.held;
        s.value = 0.0f;
        s.held = false;
        s.oneShot = false;
    }
    for (Bound& bound : bindings_) {
        const Binding& b = bound.binding;
        bound.ramp = ramp(bound.ramp, evaluate(b, devices, seat_, menus_), b, seconds);
        State& s = states_[b.action];
        if (std::fabs(bound.ramp) > std::fabs(s.value)) s.value = bound.ramp;
        if (std::fabs(bound.ramp) >= 0.5f) s.held = true;
        if (b.oneShot) s.oneShot = true;
    }
}

float Actions::value(const std::string& action) const {
    auto it = states_.find(action);
    return it == states_.end() ? 0.0f : it->second.value;
}

bool Actions::active(const std::string& action) const {
    auto it = states_.find(action);
    if (it == states_.end()) return false;
    const State& s = it->second;
    return s.oneShot ? (s.held && !s.wasHeld) : s.held;
}

std::vector<std::string> Actions::names() const {
    std::vector<std::string> out;
    for (const auto& [name, s] : states_) out.push_back(name);
    return out;
}

void applyUserControls(std::vector<ActionMap>& maps, const std::vector<ActionMap>& user) {
    for (const ActionMap& u : user) {
        std::vector<ActionMap*> targets;
        for (ActionMap& m : maps) {
            if (m.name == u.name) targets.push_back(&m);
        }
        if (targets.empty()) {
            maps.push_back(u);
            continue;
        }
        for (ActionMap* m : targets) {
            auto& b = m->bindings;
            b.erase(std::remove_if(b.begin(), b.end(),
                                   [&](const Binding& x) {
                                       return std::any_of(u.bindings.begin(), u.bindings.end(),
                                                          [&](const Binding& y) { return y.action == x.action; }) ||
                                              std::find(u.cleared.begin(), u.cleared.end(), x.action) !=
                                                  u.cleared.end();
                                   }),
                    b.end());
        }
        targets[0]->bindings.insert(targets[0]->bindings.end(), u.bindings.begin(), u.bindings.end());
    }
}

std::vector<ActionMap> loadGameControls(core::GameFiles& files, const std::string& language) {
    std::vector<ActionMap> maps;
    // The language's controls file, or English's when the install has none.
    std::string own = "controls_dx9_" + language + ".txt";
    if (!files.read(own)) own = "controls_dx9_e.txt";
    for (const std::string& name : {own, std::string("controls_xbox.txt")}) {
        auto data = files.read(name);
        if (!data) {
            core::logWarning("controls file not found: " + name);
            continue;
        }
        std::vector<std::string> unknown;
        for (ActionMap& m : parseControls(std::string(data->begin(), data->end()), &unknown)) maps.push_back(m);
        for (const std::string& u : unknown) core::logInfo(name + ": control not supported: " + u);
    }
    return maps;
}

std::string userControlsFile(const std::string& explicitFile, const std::string& settingsFolder) {
    if (!explicitFile.empty()) return explicitFile;
    if (settingsFolder.empty()) return {};
    // Engstrom's controls.toml; else an older controls.txt (the game's syntax).
    for (const char* name : {"controls.toml", "controls.txt"}) {
        const std::string candidate = settingsFolder + name;
        if (std::ifstream(candidate).good()) return candidate;
    }
    return {};
}

std::vector<ActionMap> loadControls(core::GameFiles& files, const std::string& userFile, const std::string& language) {
    if (userFile.empty()) return loadGameControls(files, language);
    std::ifstream in(userFile, std::ios::binary);
    if (!in) {
        core::logWarning("controls file not found: " + userFile);
        return loadGameControls(files, language);
    }
    std::stringstream text;
    text << in.rdbuf();
    return loadControlsOver(files, text.str(), userFile, language);
}

std::vector<ActionMap> loadControlsOver(core::GameFiles& files, const std::string& overlay, const std::string& source,
                                        const std::string& language) {
    std::vector<ActionMap> maps = loadGameControls(files, language);
    if (overlay.empty()) return maps;
    std::vector<std::string> unknown;
    try {
        applyUserControls(maps, parseControlsFile(overlay, source, &unknown));
    } catch (const std::exception& e) {
        core::logWarning(std::string("controls: ") + e.what() + "; the game's controls instead");
        return maps;
    }
    for (const std::string& u : unknown) core::logWarning(source + ": unknown control: " + u);
    core::logInfo("controls: applied " + source);
    return maps;
}

} // namespace input
