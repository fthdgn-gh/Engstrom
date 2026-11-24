#include "input/controls.h"

#include "core/text.h"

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

} // namespace input
