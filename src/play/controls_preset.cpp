#include "play/controls_preset.h"

#include "assets/frontend/languages.h"
#include "core/byte_reader.h"
#include "core/config_file.h"
#include "core/log.h"
#include "input/actions.h"
#include "platform/platform.h"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace play {

std::vector<ControlsPreset> controlsPresets() {
    std::vector<ControlsPreset> presets;
    if (auto data = core::GameFiles::readConfig("controls.toml")) {
        try {
            const toml::table config = core::parseConfig({data->begin(), data->end()}, "controls.toml");
            if (const toml::array* list = config["presets"].as_array()) {
                for (const toml::node& n : *list) {
                    const toml::table* t = n.as_table();
                    if (!t || !t->get("name")) continue;
                    // Offered only on these targets (the Vita's own layout).
                    if (const toml::array* targets = (*t)["targets"].as_array()) {
                        bool here = false;
                        for (const toml::node& target : *targets)
                            here = here || core::configText(target) == platform::target();
                        if (!here) continue;
                    }
                    ControlsPreset p;
                    p.name = core::configText(*t->get("name"));
                    p.label = t->get("label") ? core::configText(*t->get("label")) : p.name;
                    p.label = assets::portText("controls.preset." + p.name, p.label);  // in the language
                    p.file = t->get("file") ? core::configText(*t->get("file")) : std::string();
                    p.brakeReverses = (*t)["brake-reverses"].value_or(p.name != "classic");
                    presets.push_back(p);
                }
            }
        } catch (const std::exception& e) {
            core::logWarning(e.what());
        }
    }
    const auto has = [&](const std::string& name) {
        for (const ControlsPreset& p : presets) {
            if (p.name == name) return true;
        }
        return false;
    };
    if (!has("classic")) {
        presets.insert(presets.begin(), {"classic", assets::portText("controls.preset.classic"), {}, false});
    }
    if (!has(kCustomPreset)) {
        presets.push_back({kCustomPreset, assets::portText(std::string("controls.preset.") + kCustomPreset), {}});
    }
    return presets;
}

bool presetBrakeReverses(const std::string& preset) {
    for (const ControlsPreset& p : controlsPresets()) {
        if (p.name == preset) return p.brakeReverses;
    }
    return true;
}

std::string userControlsPath(const std::string& settingsFolder) {
    return settingsFolder + "controls.toml";
}

namespace {

// The bindings of Engstrom's own actions (config/controls-engstrom.toml),
// those `maps` has none for.
void addOwnActions(std::vector<input::ActionMap>& maps) {
    static const char* const kFile = "controls-engstrom.toml";
    const auto data = core::GameFiles::readConfig(kFile);
    if (!data) return;
    try {
        for (input::ActionMap& own : input::parseControlsToml({data->begin(), data->end()}, kFile, nullptr)) {
            const auto map = std::find_if(maps.begin(), maps.end(), [&](const auto& m) { return m.name == own.name; });
            if (map == maps.end()) continue;
            const std::vector<input::Binding> had = map->bindings;
            for (const input::Binding& b : own.bindings) {
                if (std::none_of(had.begin(), had.end(), [&](const auto& x) { return x.action == b.action; }))
                    map->bindings.push_back(b);
            }
        }
    } catch (const core::ParseError& e) {
        core::logWarning(e.what());
    }
}

std::vector<input::ActionMap> loadPresetControls(core::GameFiles& files, const std::string& name,
                                                 const std::string& settingsFolder, const std::string& explicitFile) {
    const std::string letter = assets::language().letter;
    if (!explicitFile.empty()) return input::loadControls(files, explicitFile, letter);
    if (name == kCustomPreset) {
        return input::loadControls(files, input::userControlsFile({}, settingsFolder), letter);
    }
    for (const ControlsPreset& p : controlsPresets()) {
        if (p.name != name || p.file.empty()) continue;
        if (auto data = core::GameFiles::readConfig(p.file)) {
            return input::loadControlsOver(files, {data->begin(), data->end()}, p.file, letter);
        }
        core::logWarning("controls preset " + name + ": no " + p.file);
    }
    return input::loadControls(files, {}, letter);
}

} // namespace

std::vector<input::ActionMap> loadPlayerControls(core::GameFiles& files, const std::string& name,
                                                 const std::string& settingsFolder, const std::string& explicitFile) {
    std::vector<input::ActionMap> maps = loadPresetControls(files, name, settingsFolder, explicitFile);
    addOwnActions(maps);
    return maps;
}

bool applySidewaysLayout(std::vector<input::ActionMap>& maps, const platform::Devices& devices,
                         const input::Seat& seat) {
    if (seat.gamepad < 0 || size_t(seat.gamepad) >= devices.gamepads.size()) return false;
    if (!devices.gamepads[size_t(seat.gamepad)].sideways) return false;
    static const char* const kFile = "controls-switch-joycon.toml";
    const auto data = core::GameFiles::readConfig(kFile);
    if (!data) {
        core::logWarning(std::string("controls: no ") + kFile);
        return false;
    }
    try {
        input::applyUserControls(maps, input::parseControlsToml({data->begin(), data->end()}, kFile, nullptr));
    } catch (const core::ParseError& e) {
        core::logWarning(e.what());
        return false;
    }
    core::logInfo("controls: a lone Joy-Con's layout on pad " + std::to_string(seat.gamepad));
    return true;
}

} // namespace play
