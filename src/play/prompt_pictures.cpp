#include "play/prompt_pictures.h"

#include "core/config_file.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"

#include <filesystem>

namespace play {

namespace {

// A pad control's place, as the pictures are named; empty: no picture.
std::string place(const input::Control& c) {
    using B = platform::GamepadButton;
    using A = platform::GamepadAxis;
    if (c.kind == input::Control::Kind::GamepadButton) {
        switch (B(c.index)) {
            case B::South:
                return "south";
            case B::East:
                return "east";
            case B::West:
                return "west";
            case B::North:
                return "north";
            case B::Back:
                return "back";
            case B::Start:
                return "start";
            case B::LeftStick:
                return "ls";
            case B::RightStick:
                return "rs";
            case B::LeftShoulder:
                return "lb";
            case B::RightShoulder:
                return "rb";
            case B::DpadUp:
                return "dpad_up";
            case B::DpadDown:
                return "dpad_down";
            case B::DpadLeft:
                return "dpad_left";
            case B::DpadRight:
                return "dpad_right";
            default:
                return {};
        }
    }
    if (c.kind == input::Control::Kind::GamepadAxis) {
        if (A(c.index) == A::LeftTrigger) return "lt";
        if (A(c.index) == A::RightTrigger) return "rt";
    }
    return {};
}

const char* layout(platform::GamepadFamily family) {
    switch (family) {
        case platform::GamepadFamily::Shapes:
            return "shapes";
        case platform::GamepadFamily::LettersMirrored:
            return "letters-mirrored";
        default:
            return "letters";
    }
}

} // namespace

PromptPictures::PromptPictures(const std::vector<input::ActionMap>& controls, std::string portDir)
    : portDir_(std::move(portDir)) {
    // The UI map's first pad binding of each action.
    std::map<std::string, std::string> byAction;
    for (const input::ActionMap& m : controls) {
        if (m.name != "UI") continue;
        for (const input::Binding& b : m.bindings) {
            const std::string p = place(b.control);
            if (!p.empty() && !byAction.count(b.action)) byAction[b.action] = p;
        }
    }
    for (const core::GameFiles::ConfigText& file : core::GameFiles::readConfigLayers("prompts.toml")) {
        try {
            const toml::table t = core::parseConfig(file.text, file.source);
            if (const toml::table* textures = t["textures"].as_table()) {
                for (const auto& [name, action] : *textures) {
                    const auto it = byAction.find(core::configText(action));
                    if (it != byAction.end()) places_[core::toLower(std::string(name.str()))] = it->second;
                }
            }
        } catch (const std::exception& e) {
            core::logWarning(e.what());
        }
    }
}

std::string PromptPictures::picture(const std::string& texture, const input::PromptDevice& device) const {
    if (!device.pad) return {};
    const auto it = places_.find(core::toLower(texture));
    if (it == places_.end()) return {};
    return (std::filesystem::path(portDir_) / "data" / "prompts" / layout(device.family) / (it->second + ".png"))
        .string();
}

} // namespace play
