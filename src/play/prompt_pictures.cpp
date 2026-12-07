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
    // The sheets' indexes: the cells' size, the columns, the names in order.
    for (const char* sheet : {"letters", "letters-mirrored", "shapes", "keys"}) {
        const std::filesystem::path base = std::filesystem::path(portDir_) / "data" / "prompts" / sheet;
        const auto text = core::GameFiles::readFile(base.string() + ".toml");
        if (!text) continue;
        try {
            const toml::table t = core::parseConfig({text->begin(), text->end()}, base.string() + ".toml");
            const int cell = int(t["cell"].value_or(int64_t(64))), columns = int(t["columns"].value_or(int64_t(8)));
            const toml::array* names = t["names"].as_array();
            for (size_t i = 0; names && columns > 0 && i < names->size(); ++i) {
                const int x = int(i % size_t(columns)) * cell, y = int(i / size_t(columns)) * cell;
                glyphs_[sheet][core::toLower(core::configText((*names)[i]))] =
                    base.string() + ".png@" + std::to_string(x) + "," + std::to_string(y) + "," + std::to_string(cell) +
                    "," + std::to_string(cell);
            }
        } catch (const std::exception& e) {
            core::logWarning(e.what());
        }
    }
    // The UI map's first pad binding of each action; the driving map's
    // first key and first pad binding of each.
    std::map<std::string, std::string> byAction, uiKey, driveKey, drivePad;
    for (const input::ActionMap& m : controls) {
        for (const input::Binding& b : m.bindings) {
            const std::string p = place(b.control);
            const std::string name = input::controlName(b.control);
            const bool key = b.control.kind == input::Control::Kind::Key && name.rfind("KEY_", 0) == 0;
            if (m.name == "UI") {
                if (!p.empty() && !byAction.count(b.action)) byAction[b.action] = p;
                if (key && !uiKey.count(b.action)) uiKey[b.action] = core::toLower(name.substr(4));
            }
            if (m.name != "DRIVER1") continue;
            if (!p.empty() && !drivePad.count(b.action)) drivePad[b.action] = p;
            if (key && !driveKey.count(b.action)) driveKey[b.action] = core::toLower(name.substr(4));
        }
    }
    for (const core::GameFiles::ConfigText& file : core::GameFiles::readConfigLayers("prompts.toml")) {
        try {
            const toml::table t = core::parseConfig(file.text, file.source);
            if (const toml::table* textures = t["textures"].as_table()) {
                for (const auto& [name, action] : *textures) {
                    const std::string texture = core::toLower(std::string(name.str()));
                    actions_[texture] = core::configText(action);
                    const auto it = byAction.find(core::configText(action));
                    if (it != byAction.end()) places_[texture] = it->second;
                    const auto k = uiKey.find(core::configText(action));
                    if (k != uiKey.end()) keys_[texture] = k->second;
                }
            }
            if (const toml::table* pairs = t["pairs"].as_table()) {
                for (const auto& [name, actions] : *pairs) {
                    const toml::array* a = actions.as_array();
                    if (!a || a->size() != 2) continue;
                    Pair p;
                    for (size_t i = 0; i < 2; ++i) {
                        const std::string action = core::configText((*a)[i]);
                        if (auto k = driveKey.find(action); k != driveKey.end()) p.keys[i] = k->second;
                        if (auto q = drivePad.find(action); q != drivePad.end()) p.places[i] = q->second;
                    }
                    pairs_[core::toLower(std::string(name.str()))] = p;
                }
            }
        } catch (const std::exception& e) {
            core::logWarning(e.what());
        }
    }
}

std::string PromptPictures::glyph(const std::string& sheet, const std::string& name) const {
    const auto s = glyphs_.find(sheet);
    if (s == glyphs_.end()) return {};
    const auto g = s->second.find(name);
    return g == s->second.end() ? std::string() : g->second;
}

std::string PromptPictures::action(const std::string& texture) const {
    const auto it = actions_.find(core::toLower(texture));
    return it == actions_.end() ? std::string() : it->second;
}

std::string PromptPictures::picture(const std::string& texture, const input::PromptDevice& device) const {
    const std::string sheet = device.pad ? layout(device.family) : "keys";
    if (const auto pair = pairs_.find(core::toLower(texture)); pair != pairs_.end()) {
        // Both controls drawn, or the game's picture.
        std::string out;
        for (int i = 0; i < 2; ++i) {
            const std::string g = glyph(sheet, device.pad ? pair->second.places[i] : pair->second.keys[i]);
            if (g.empty()) return {};
            out += (i ? "|" : "") + g;
        }
        return out;
    }
    const auto& names = device.pad ? places_ : keys_;
    const auto it = names.find(core::toLower(texture));
    if (it == names.end()) return {};
    // A menu action (the UI map's) on a Nintendo-layout pad: the button
    // input::menuButton reads, South and East traded.
    std::string where = it->second;
    if (device.pad && device.family == platform::GamepadFamily::LettersMirrored) {
        where = where == "south" ? "east" : where == "east" ? "south" : where;
    }
    return glyph(sheet, where);
}

} // namespace play
