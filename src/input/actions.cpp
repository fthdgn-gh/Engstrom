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

bool isButton(const Control& c) {
    return c.kind == Control::Kind::Key || c.kind == Control::Kind::GamepadButton ||
           c.kind == Control::Kind::JoystickButton;
}

// Attack / Decay a binding gives none of: the game's 1000 a second, at once
// in practice.
constexpr float kInstant = 1000.0f;

float rate(float perSecond, double seconds) {
    return float((perSecond > 0.0f ? perSecond : kInstant) * seconds);
}

// Moves `v` towards `target`, by `up` away from 0 and `down` back towards
// it; a target on the other side of 0 starts from 0.
float approach(float v, float target, float up, float down) {
    if (v * target < 0.0f) v = 0.0f;
    const float step = std::fabs(target) > std::fabs(v) ? up : down;
    return v < target ? std::min(target, v + step) : std::max(target, v - step);
}

// A binding's next value, as the game's bindings read (docs/formats/controls.md,
// "How a binding reads"). `v` is the binding's value of the last update.
float advance(float v, const Binding& b, const platform::Devices& d, const Seat& seat, bool menus, double seconds) {
    const float raw = read(b.control, d, seat, menus);
    const float up = rate(b.attack, seconds), down = rate(b.decay, seconds);
    if (!b.analogue) {
        // A button as is; an axis is pressed past the dead zone, on the
        // side its sign names (positive when none).
        if (isButton(b.control)) return raw;
        return raw * (b.sign < 0 ? -1.0f : 1.0f) > b.deadzone ? 1.0f : 0.0f;
    }
    if (b.control2.valid()) {
        if (!isButton(b.control)) return read(b.control2, d, seat, menus) - raw;  // two axes: no dead zone
        // Two keys: control towards -1, control2 towards +1, each starting
        // from 0 when the value was on the other side; neither held, back
        // to 0 at the decay.
        const bool minus = raw > 0.5f, plus = read(b.control2, d, seat, menus) > 0.5f;
        if (minus) v = std::min(v, 0.0f) - up;
        if (plus) v = std::max(v, 0.0f) + up;
        if (!minus && !plus) v = v > 0.0f ? std::max(0.0f, v - down) : std::min(0.0f, v + down);
        return std::clamp(v, -1.0f, 1.0f);
    }
    if (isButton(b.control)) return std::clamp(v + (raw > 0.5f ? up : -down), 0.0f, 1.0f);
    // An axis: a signed binding only its half, made positive; 0 inside the
    // dead zone, the rest rescaled so Saturation reads 1. A Deadzone of
    // 0.01, as every shipped file gives its steering axes, reads as 0.2.
    float t = raw;
    if (b.sign > 0) t = std::max(0.0f, raw);
    if (b.sign < 0) t = std::max(0.0f, -raw);
    const float deadzone = b.deadzone >= 0.009f && b.deadzone <= 0.011f ? kDefaultDeadzone : b.deadzone;
    float target = 0.0f;
    if (std::fabs(t) > deadzone && b.saturation > deadzone) {
        target = std::clamp((t - std::copysign(deadzone, t)) / (b.saturation - deadzone), -1.0f, 1.0f);
    }
    return approach(v, target, up, down);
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
        if (b.hold > 0.0f || b.tap > 0.0f) {
            // Held long enough, or let go soon enough: on for one update.
            const bool down = read(b.control, devices, seat_, menus_) > 0.5f;
            const double before = bound.heldFor;
            bound.heldFor = down ? before + seconds : 0.0;
            const bool held = down && b.hold > 0.0f && before < b.hold && bound.heldFor >= b.hold;
            const bool tapped = !down && b.tap > 0.0f && before > 0.0 && before < b.tap;
            bound.ramp = held || tapped ? 1.0f : 0.0f;
        } else {
            bound.ramp = advance(bound.ramp, b, devices, seat_, menus_, seconds);
        }
        State& s = states_[b.action];
        if (std::fabs(bound.ramp) > std::fabs(s.value)) s.value = bound.ramp;
        if (std::fabs(bound.ramp) >= 0.5f) s.held = true;
        if (b.oneShot) s.oneShot = true;
    }
    for (const auto& [action, v] : fed_) {
        const auto it = states_.find(action);
        if (it == states_.end()) continue;
        State& s = it->second;
        if (std::fabs(v) > std::fabs(s.value)) s.value = v;
        if (std::fabs(v) >= 0.5f) s.held = true;
    }
    fed_.clear();
}

float Actions::value(const std::string& action) const {
    auto it = states_.find(action);
    return it == states_.end() ? 0.0f : it->second.value;
}

void Actions::spendPresses() {
    for (Bound& bound : bindings_) {
        const Binding& b = bound.binding;
        if (bound.heldFor > 0.0) bound.heldFor = std::max(b.hold, b.tap);
    }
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
