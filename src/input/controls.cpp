#include "input/controls.h"

#include "core/config_file.h"
#include "core/text.h"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <sstream>

namespace input {

namespace {

using platform::GamepadAxis;
using platform::GamepadButton;
using platform::Key;

const std::map<std::string, Key>& keyNames() {
    // DirectInput key names (DIK_*) as the controls files spell them.
    static const std::map<std::string, Key> names = [] {
        std::map<std::string, Key> m;
        for (int i = 0; i < 26; ++i) m[std::string("KEY_") + char('A' + i)] = Key(int(Key::A) + i);
        for (int i = 0; i < 10; ++i) {
            m["KEY_" + std::to_string(i)] = Key(int(Key::Num0) + i);
            m["KEY_NUMPAD" + std::to_string(i)] = Key(int(Key::Numpad0) + i);
        }
        for (int i = 0; i < 12; ++i) m["KEY_F" + std::to_string(i + 1)] = Key(int(Key::F1) + i);
        const std::pair<const char*, Key> others[] = {
            {"KEY_UP", Key::Up},
            {"KEY_DOWN", Key::Down},
            {"KEY_LEFT", Key::Left},
            {"KEY_RIGHT", Key::Right},
            {"KEY_SPACE", Key::Space},
            {"KEY_RETURN", Key::Return},
            {"KEY_ESCAPE", Key::Escape},
            {"KEY_TAB", Key::Tab},
            {"KEY_BACK", Key::Backspace},
            {"KEY_INSERT", Key::Insert},
            {"KEY_DELETE", Key::Delete},
            {"KEY_HOME", Key::Home},
            {"KEY_END", Key::End},
            {"KEY_PRIOR", Key::PageUp},
            {"KEY_PGUP", Key::PageUp},
            {"KEY_NEXT", Key::PageDown},
            {"KEY_PGDN", Key::PageDown},
            {"KEY_LCONTROL", Key::LeftControl},
            {"KEY_RCONTROL", Key::RightControl},
            {"KEY_LSHIFT", Key::LeftShift},
            {"KEY_RSHIFT", Key::RightShift},
            {"KEY_LMENU", Key::LeftAlt},
            {"KEY_RMENU", Key::RightAlt},
            {"KEY_COMMA", Key::Comma},
            {"KEY_PERIOD", Key::Period},
            {"KEY_MINUS", Key::Minus},
            {"KEY_EQUALS", Key::Equals},
        };
        for (const auto& [name, key] : others) m[name] = key;
        return m;
    }();
    return names;
}

// Xbox controls (controls_xbox.txt). BLACK and WHITE were the original Xbox
// pad's extra buttons; they map to the later pads' shoulder buttons.
const std::map<std::string, Control>& gamepadNames() {
    static const std::map<std::string, Control> names = [] {
        auto axis = [](GamepadAxis a) { return Control{Control::Kind::GamepadAxis, int(a)}; };
        auto button = [](GamepadButton b) { return Control{Control::Kind::GamepadButton, int(b)}; };
        return std::map<std::string, Control>{
            {"GAMEPAD_LEFT_THUMB_X", axis(GamepadAxis::LeftX)},
            {"GAMEPAD_LEFT_THUMB_Y", axis(GamepadAxis::LeftY)},
            {"GAMEPAD_RIGHT_THUMB_X", axis(GamepadAxis::RightX)},
            {"GAMEPAD_RIGHT_THUMB_Y", axis(GamepadAxis::RightY)},
            {"GAMEPAD_LEFT_TRIGGER", axis(GamepadAxis::LeftTrigger)},
            {"GAMEPAD_RIGHT_TRIGGER", axis(GamepadAxis::RightTrigger)},
            {"GAMEPAD_A", button(GamepadButton::South)},
            {"GAMEPAD_B", button(GamepadButton::East)},
            {"GAMEPAD_X", button(GamepadButton::West)},
            {"GAMEPAD_Y", button(GamepadButton::North)},
            {"GAMEPAD_BLACK", button(GamepadButton::RightShoulder)},
            {"GAMEPAD_WHITE", button(GamepadButton::LeftShoulder)},
            {"GAMEPAD_BACK", button(GamepadButton::Back)},
            {"GAMEPAD_START", button(GamepadButton::Start)},
            {"GAMEPAD_LEFT_THUMB", button(GamepadButton::LeftStick)},
            {"GAMEPAD_RIGHT_THUMB", button(GamepadButton::RightStick)},
            {"GAMEPAD_DPAD_UP", button(GamepadButton::DpadUp)},
            {"GAMEPAD_DPAD_DOWN", button(GamepadButton::DpadDown)},
            {"GAMEPAD_DPAD_LEFT", button(GamepadButton::DpadLeft)},
            {"GAMEPAD_DPAD_RIGHT", button(GamepadButton::DpadRight)},
        };
    }();
    return names;
}

// Values may be quoted ("DIKEYBOARD_H 'Horn'"); keep the first word.
std::string firstWord(std::string s) {
    s = core::trim(s);
    if (!s.empty() && s[0] == '"') s = s.substr(1);
    const size_t end = s.find_first_of(" \t\"");
    return end == std::string::npos ? s : s.substr(0, end);
}

} // namespace

Control parseControl(const std::string& name) {
    const std::string n = core::toUpper(name);
    if (auto it = keyNames().find(n); it != keyNames().end()) return {Control::Kind::Key, int(it->second)};
    if (auto it = gamepadNames().find(n); it != gamepadNames().end()) return it->second;
    // Generic game devices (DirectInput joysticks): AXIS_X, AXIS_Y, AXIS_Z,
    // AXIS_RX, AXIS_RY, AXIS_RZ in DirectInput's order, BUTTON_<n>.
    static const char* const kAxes[] = {"AXIS_X", "AXIS_Y", "AXIS_Z", "AXIS_RX", "AXIS_RY", "AXIS_RZ"};
    for (int i = 0; i < 6; ++i) {
        if (n == kAxes[i]) return {Control::Kind::JoystickAxis, i};
    }
    if (n.rfind("BUTTON_", 0) == 0 && n.size() > 7) {
        return {Control::Kind::JoystickButton, std::atoi(n.c_str() + 7)};
    }
    return {};
}

std::vector<ActionMap> parseControls(const std::string& text, std::vector<std::string>* unknown) {
    std::vector<ActionMap> maps;
    ActionMap* map = nullptr;
    bool skipMap = false;  // DirectInput action-mapping section
    Binding binding;
    bool inAction = false;
    std::string controlName, control2Name;

    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
        line = core::trim(line);
        if (line.empty() || line[0] == ';') continue;
        std::string key = line, value;
        if (const size_t space = line.find_first_of(" \t"); space != std::string::npos) {
            key = line.substr(0, space);
            value = core::trim(line.substr(space));
        }
        key = core::toLower(key);

        if (key == "[beginactionmap]") {
            maps.push_back({});
            map = &maps.back();
            skipMap = false;
        } else if (key == "[endactionmap]") {
            map = nullptr;
        } else if (key == "[beginaction]") {
            binding = Binding{};
            controlName.clear();
            control2Name.clear();
            inAction = true;
        } else if (key == "[endaction]") {
            inAction = false;
            if (!map || skipMap) continue;
            binding.control = parseControl(controlName);
            if (!control2Name.empty()) binding.control2 = parseControl(control2Name);
            if (!binding.control.valid() || (!control2Name.empty() && !binding.control2.valid())) {
                if (unknown) unknown->push_back(binding.action + ": " + controlName);
                continue;
            }
            map->bindings.push_back(binding);
        } else if (inAction) {
            if (key == "name")
                binding.action = value;
            else if (key == "type")
                binding.analogue = core::toUpper(value) == "ANALOGUE";
            else if (key == "control")
                controlName = firstWord(value);
            else if (key == "control2")
                control2Name = firstWord(value);
            else if (key == "sign")
                binding.sign = core::toUpper(value) == "NEGATIVE" ? -1 : 1;
            else if (key == "deadzone")
                binding.deadzone = std::strtof(value.c_str(), nullptr);
            else if (key == "saturation")
                binding.saturation = std::strtof(value.c_str(), nullptr);
            else if (key == "oneshot")
                binding.oneShot = true;
            else if (key == "attack")
                binding.attack = std::strtof(value.c_str(), nullptr);
            else if (key == "decay")
                binding.decay = std::strtof(value.c_str(), nullptr);
        } else if (map) {
            if (key == "name")
                map->name = value;
            else if (key == "device")
                skipMap = core::toUpper(value) == "ACTION_MAP";
        }
    }
    return maps;
}

std::string controlName(const Control& control) {
    switch (control.kind) {
        case Control::Kind::Key:
            for (const auto& [name, key] : keyNames()) {
                if (int(key) == control.index) return name;
            }
            return {};
        case Control::Kind::GamepadAxis:
        case Control::Kind::GamepadButton:
            for (const auto& [name, c] : gamepadNames()) {
                if (c.kind == control.kind && c.index == control.index) return name;
            }
            return {};
        case Control::Kind::JoystickAxis: {
            static const char* const kAxes[] = {"AXIS_X", "AXIS_Y", "AXIS_Z", "AXIS_RX", "AXIS_RY", "AXIS_RZ"};
            return control.index >= 0 && control.index < 6 ? kAxes[control.index] : std::string();
        }
        case Control::Kind::JoystickButton:
            return "BUTTON_" + std::to_string(control.index);
        case Control::Kind::None:
            break;
    }
    return {};
}

std::string writeControls(const std::vector<ActionMap>& maps) {
    std::ostringstream out;
    for (const ActionMap& map : maps) {
        out << "[BeginActionMap]\nName " << map.name << "\n\n";
        for (const Binding& b : map.bindings) {
            const std::string control = controlName(b.control);
            if (control.empty()) continue;
            out << "[BeginAction]\nName " << b.action << "\nType " << (b.analogue ? "ANALOGUE" : "DIGITAL") << "\n";
            out << "Control " << control << "\n";
            if (b.control2.valid()) out << "Control2 " << controlName(b.control2) << "\n";
            if (b.sign != 0) out << "Sign " << (b.sign < 0 ? "NEGATIVE" : "POSITIVE") << "\n";
            if (b.deadzone != kDefaultDeadzone) out << "Deadzone " << b.deadzone << "\n";
            if (b.saturation != 1.0f) out << "Saturation " << b.saturation << "\n";
            if (b.oneShot) out << "OneShot\n";
            if (b.attack != 0.0f) out << "Attack " << b.attack << "\n";
            if (b.decay != 0.0f) out << "Decay " << b.decay << "\n";
            out << "[EndAction]\n\n";
        }
        out << "[EndActionMap]\n\n";
    }
    return out.str();
}

std::vector<ActionMap> parseControlsToml(const std::string& text, const std::string& source,
                                         std::vector<std::string>* unknown) {
    const toml::table file = core::parseConfig(text, source);
    std::vector<ActionMap> maps;
    for (const auto& [mapName, mapNode] : file) {
        const toml::table* actions = mapNode.as_table();
        if (!actions) core::configError(mapNode, source, "expected a [map] of actions");
        ActionMap map{std::string(mapName.str()), {}, {}};
        for (const auto& [action, list] : *actions) {
            const toml::array* bindings = list.as_array();
            if (!bindings) core::configError(list, source, "expected a list of bindings");
            if (bindings->empty()) map.cleared.push_back(std::string(action.str()));
            for (const toml::node& n : *bindings) {
                const toml::table* t = n.as_table();
                if (!t) core::configError(n, source, "expected a binding { control = ... }");
                Binding b;
                b.action = std::string(action.str());
                std::string control, control2;
                for (const auto& field : *t) {
                    const std::string k(field.first.str());
                    const toml::node& value = field.second;
                    const auto number = [&] {
                        const auto v = value.value<double>();
                        if (!v) core::configError(value, source, k + ": expected a number");
                        return float(*v);
                    };
                    const auto flag = [&] {
                        const auto v = value.value<bool>();
                        if (!v) core::configError(value, source, k + ": expected true or false");
                        return *v;
                    };
                    if (k == "control") {
                        control = core::configText(value);
                    } else if (k == "control2") {
                        control2 = core::configText(value);
                    } else if (k == "analogue") {
                        b.analogue = flag();
                    } else if (k == "one_shot") {
                        b.oneShot = flag();
                    } else if (k == "sign") {
                        const std::string s = core::toLower(core::configText(value));
                        if (s != "negative" && s != "positive") {
                            core::configError(value, source, "sign: expected \"negative\" or \"positive\"");
                        }
                        b.sign = s == "negative" ? -1 : 1;
                    } else if (k == "deadzone") {
                        b.deadzone = number();
                    } else if (k == "saturation") {
                        b.saturation = number();
                    } else if (k == "attack") {
                        b.attack = number();
                    } else if (k == "decay") {
                        b.decay = number();
                    } else if (k == "hold") {
                        b.hold = number();
                    } else if (k == "tap") {
                        b.tap = number();
                    } else {
                        core::configError(value, source, "unknown binding field " + k);
                    }
                }
                if (control.empty()) core::configError(n, source, b.action + ": a binding needs a control");
                b.control = parseControl(control);
                if (!control2.empty()) b.control2 = parseControl(control2);
                if (!b.control.valid() || (!control2.empty() && !b.control2.valid())) {
                    if (unknown) unknown->push_back(b.action + ": " + (b.control.valid() ? control2 : control));
                    continue;
                }
                map.bindings.push_back(b);
            }
        }
        maps.push_back(map);
    }
    return maps;
}

std::string writeControlsToml(const std::vector<ActionMap>& maps) {
    const auto number = [](float v) {
        std::ostringstream s;
        s << v;
        std::string t = s.str();
        if (t.find_first_of(".e") == std::string::npos) t += ".0";
        return t;
    };
    // Maps of the same name (the game's files have several) as one table.
    std::vector<ActionMap> merged;
    for (const ActionMap& m : maps) {
        auto it = std::find_if(merged.begin(), merged.end(), [&](const ActionMap& x) { return x.name == m.name; });
        if (it == merged.end()) {
            merged.push_back(m);
        } else {
            it->bindings.insert(it->bindings.end(), m.bindings.begin(), m.bindings.end());
            it->cleared.insert(it->cleared.end(), m.cleared.begin(), m.cleared.end());
        }
    }
    std::ostringstream out;
    for (const ActionMap& map : merged) {
        if (map.name.empty()) continue;
        // Each action once, at its first binding, with all of its bindings.
        std::vector<std::string> order;
        for (const Binding& b : map.bindings) {
            if (std::find(order.begin(), order.end(), b.action) == order.end()) order.push_back(b.action);
        }
        // Unbound actions (ActionMap::cleared) as empty lists.
        std::vector<std::string> cleared;
        for (const std::string& action : map.cleared) {
            if (std::find(order.begin(), order.end(), action) == order.end() &&
                std::find(cleared.begin(), cleared.end(), action) == cleared.end()) {
                cleared.push_back(action);
            }
        }
        out << "[" << map.name << "]\n";
        for (const std::string& action : cleared) out << action << " = []\n";
        for (const std::string& action : order) {
            out << action << " = [\n";
            for (const Binding& b : map.bindings) {
                const std::string control = controlName(b.control);
                if (b.action != action || control.empty()) continue;
                out << "    { control = \"" << control << "\"";
                if (b.control2.valid()) out << ", control2 = \"" << controlName(b.control2) << "\"";
                if (b.analogue) out << ", analogue = true";
                if (b.sign != 0) out << ", sign = \"" << (b.sign < 0 ? "negative" : "positive") << "\"";
                if (b.deadzone != kDefaultDeadzone) out << ", deadzone = " << number(b.deadzone);
                if (b.saturation != 1.0f) out << ", saturation = " << number(b.saturation);
                if (b.oneShot) out << ", one_shot = true";
                if (b.attack != 0.0f) out << ", attack = " << number(b.attack);
                if (b.decay != 0.0f) out << ", decay = " << number(b.decay);
                if (b.hold != 0.0f) out << ", hold = " << number(b.hold);
                if (b.tap != 0.0f) out << ", tap = " << number(b.tap);
                out << " },\n";
            }
            out << "]\n";
        }
        out << "\n";
    }
    return out.str();
}

std::vector<ActionMap> parseControlsFile(const std::string& text, const std::string& source,
                                         std::vector<std::string>* unknown) {
    const bool toml = source.size() >= 5 && core::toLower(source.substr(source.size() - 5)) == ".toml";
    return toml ? parseControlsToml(text, source, unknown) : parseControls(text, unknown);
}

std::map<std::string, ActionLabel> parseActionLabels(const std::string& text) {
    // The name is the quoted part after the control: 'Steer Left'.
    const auto quoted = [](const std::string& value) {
        const size_t a = value.find('\'');
        const size_t b = a == std::string::npos ? a : value.find('\'', a + 1);
        return b == std::string::npos ? std::string() : value.substr(a + 1, b - a - 1);
    };
    std::map<std::string, ActionLabel> labels;
    std::string action;
    ActionLabel block;
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
        line = core::trim(line);
        std::string key = line, value;
        if (const size_t space = line.find_first_of(" \t"); space != std::string::npos) {
            key = line.substr(0, space);
            value = core::trim(line.substr(space));
        }
        key = core::toLower(key);
        if (key == "[beginaction]") action.clear(), block = {};
        if (key == "name") action = value;
        if (key == "control") block.control = quoted(value);
        if (key == "control2") block.control2 = quoted(value);
        if (key != "[endaction]" || action.empty() || block.control.empty()) continue;
        // A pair's names (Steer Left, Steer Right) over a single control's (Steering).
        ActionLabel& l = labels[action];
        if (!block.control2.empty() && l.control2.empty()) {
            l = block;
        } else if (l.control.empty()) {
            l.control = block.control;
        }
    }
    return labels;
}

std::string displayName(const Control& control, platform::GamepadFamily family, int sign) {
    using F = platform::GamepadFamily;
    switch (control.kind) {
        case Control::Kind::Key: {
            static const std::map<int, std::string> special = {
                {int(Key::Up), "UP"},
                {int(Key::Down), "DOWN"},
                {int(Key::Left), "LEFT"},
                {int(Key::Right), "RIGHT"},
                {int(Key::Return), "ENTER"},
                {int(Key::Backspace), "BACKSPACE"},
                {int(Key::PageUp), "PAGE UP"},
                {int(Key::PageDown), "PAGE DOWN"},
                {int(Key::LeftControl), "LEFT CTRL"},
                {int(Key::RightControl), "RIGHT CTRL"},
                {int(Key::LeftShift), "LEFT SHIFT"},
                {int(Key::RightShift), "RIGHT SHIFT"},
                {int(Key::LeftAlt), "LEFT ALT"},
                {int(Key::RightAlt), "RIGHT ALT"},
                {int(Key::Escape), "ESC"},
            };
            if (auto it = special.find(control.index); it != special.end()) return it->second;
            std::string name = controlName(control);
            if (name.rfind("KEY_NUMPAD", 0) == 0) return "NUM " + name.substr(10);
            return name.rfind("KEY_", 0) == 0 ? name.substr(4) : name;
        }
        case Control::Kind::GamepadButton: {
            // South, East, West, North, Back, Guide, Start, sticks, shoulders, D-pad.
            static const char* const kLetters[] = {"A",     "B",        "X",          "Y",          "VIEW",
                                                   "GUIDE", "MENU",     "LS",         "RS",         "LB",
                                                   "RB",    "D-PAD UP", "D-PAD DOWN", "D-PAD LEFT", "D-PAD RIGHT"};
            static const char* const kShapes[] = {"CROSS", "CIRCLE",   "SQUARE",     "TRIANGLE",   "CREATE",
                                                  "HOME",  "OPTIONS",  "L3",         "R3",         "L1",
                                                  "R1",    "D-PAD UP", "D-PAD DOWN", "D-PAD LEFT", "D-PAD RIGHT"};
            static const char* const kMirrored[] = {"B",    "A",        "Y",          "X",           "MINUS",
                                                    "HOME", "PLUS",     "LEFT STICK", "RIGHT STICK", "L",
                                                    "R",    "D-PAD UP", "D-PAD DOWN", "D-PAD LEFT",  "D-PAD RIGHT"};
            if (control.index < 0 || control.index >= int(GamepadButton::Count)) return {};
            const char* const* names = family == F::Shapes            ? kShapes
                                       : family == F::LettersMirrored ? kMirrored
                                                                      : kLetters;
            return names[control.index];
        }
        case Control::Kind::GamepadAxis: {
            const bool shapes = family == F::Shapes, mirrored = family == F::LettersMirrored;
            const std::string lt = shapes ? "L2" : mirrored ? "ZL" : "LT", rt = shapes ? "R2" : mirrored ? "ZR" : "RT";
            switch (GamepadAxis(control.index)) {
                case GamepadAxis::LeftX:
                    return sign < 0 ? "LEFT STICK LEFT" : sign > 0 ? "LEFT STICK RIGHT" : "LEFT STICK";
                // Y is up (as XInput's; the platform layer turns SDL's round).
                case GamepadAxis::LeftY:
                    return sign < 0 ? "LEFT STICK DOWN" : sign > 0 ? "LEFT STICK UP" : "LEFT STICK";
                case GamepadAxis::RightX:
                    return sign < 0 ? "RIGHT STICK LEFT" : sign > 0 ? "RIGHT STICK RIGHT" : "RIGHT STICK";
                case GamepadAxis::RightY:
                    return sign < 0 ? "RIGHT STICK DOWN" : sign > 0 ? "RIGHT STICK UP" : "RIGHT STICK";
                case GamepadAxis::LeftTrigger:
                    return lt;
                case GamepadAxis::RightTrigger:
                    return rt;
                default:
                    return {};
            }
        }
        case Control::Kind::JoystickAxis: {
            std::string name = controlName(control);
            return name.empty() ? name : "AXIS " + name.substr(5);
        }
        case Control::Kind::JoystickButton:
            return "BUTTON " + std::to_string(control.index);
        case Control::Kind::None:
            break;
    }
    return {};
}

} // namespace input
