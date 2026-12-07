#include "play/player_controls.h"

#include "assets/frontend/languages.h"
#include "core/log.h"
#include "input/actions.h"
#include "play/controls_preset.h"

#include <fstream>
#include <sstream>

namespace play {

PlayerControls::PlayerControls(std::string settingsFolder, game::Options& options, int seat)
    : settingsFolder_(std::move(settingsFolder)), options_(options), seat_(seat) {}

std::string PlayerControls::customFile() const {
    if (seat_ == 0) return input::userControlsFile({}, settingsFolder_);  // controls.toml, or an older controls.txt
    const std::string file = settingsFolder_ + "controls-" + std::to_string(seat_ + 1) + ".toml";
    return std::ifstream(file).good() ? file : std::string();
}

input::ControlsChoice PlayerControls::machine() const {
    input::ControlsChoice c;
    c.preset = seat_ == 0 ? options_.controlsPreset : options_.secondControlsPreset;
    c.brakeReverses = seat_ == 0 ? options_.brakeReverses : options_.secondBrakeReverses;
    const std::string file = customFile();
    if (file.empty()) return c;
    std::ifstream in(file, std::ios::binary);
    if (!in) return c;
    std::stringstream text;
    text << in.rdbuf();
    try {
        c.custom = input::parseControlsFile(text.str(), file);
        c.hasCustom = true;
    } catch (const std::exception& e) {
        core::logWarning(std::string("controls: ") + e.what());
    }
    return c;
}

input::ControlsChoice PlayerControls::choice() const {
    if (driver()) {
        if (const auto bytes = profile_.read ? profile_.read() : std::nullopt) {
            if (auto c = input::parseControlsSection(*bytes)) return *c;
            core::logWarning("controls: the profile's are of a later Engstrom; the machine's used");
        }
    }
    return machine();
}

bool PlayerControls::save(const input::ControlsChoice& choice) {
    if (driver()) {
        if (!profile_.write || !profile_.write(input::writeControlsSection(choice))) {
            core::logWarning("controls: cannot write the profile's");
            return false;
        }
        core::logInfo("controls: saved in the profile (" + choice.preset + ")");
        return true;
    }
    (seat_ == 0 ? options_.controlsPreset : options_.secondControlsPreset) = choice.preset;
    (seat_ == 0 ? options_.brakeReverses : options_.secondBrakeReverses) = choice.brakeReverses;
    if (!choice.hasCustom) return true;
    const std::string file = seat_ == 0 ? userControlsPath(settingsFolder_)
                                        : settingsFolder_ + "controls-" + std::to_string(seat_ + 1) + ".toml";
    std::ofstream out(file, std::ios::binary);
    out << "# Engstrom's controls over the game's (its CONTROLS page writes the driving\n"
           "# actions here): per map, per action, the bindings that replace the game's.\n"
           "# docs/formats/controls.md, \"Your own bindings\".\n\n"
        << input::writeControlsToml(choice.custom);
    if (!out) {
        core::logWarning("controls: cannot write " + file);
        return false;
    }
    core::logInfo("controls: saved " + file);
    return true;
}

bool PlayerControls::brakeReverses() const {
    const input::ControlsChoice c = choice();
    return c.brakeReverses.value_or(presetBrakeReverses(c.preset));
}

std::vector<input::ActionMap> PlayerControls::load(core::GameFiles& files) const {
    return load(files, choice().preset);
}

std::vector<input::ActionMap> PlayerControls::load(core::GameFiles& files, const std::string& preset) const {
    if (preset != kCustomPreset) return loadPlayerControls(files, preset, settingsFolder_);
    std::vector<input::ActionMap> maps = input::loadGameControls(files, assets::language().letter);
    const input::ControlsChoice c = choice();
    if (c.hasCustom) input::applyUserControls(maps, c.custom);
    return maps;
}

} // namespace play
