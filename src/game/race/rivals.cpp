#include "game/race/rivals.h"

#include "core/config_file.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"

#include <cstdio>
#include <exception>

namespace game {

void addRivalTuning(RivalTuning& tuning, const std::string& text, const std::string& source) {
    for (const auto& [name, node] : core::parseConfig(text, source)) {
        const toml::node& value = node;
        const std::string key = core::toLower(std::string(name.str()));
        const auto number = [&](double least, double most) {
            const auto v = value.value<double>();
            if (!v || !(*v >= least && *v <= most)) {
                core::configError(
                    value, source,
                    key + ": expected " + std::to_string(int(least)) + " to " + std::to_string(int(most)));
            }
            return float(*v);
        };
        if (key == "skill") {
            tuning.skill = number(-1, 1);
        } else if (key == "catch-up") {
            tuning.catchUp = number(0, 2);
        } else if (key == "ease-off") {
            tuning.easeOff = number(0, 2);
        } else if (key == "mistakes") {
            tuning.mistakes = number(0, 10);
        } else {
            core::configError(value, source, "unknown key " + key);
        }
    }
}

RivalTuning readRivalTuning() {
    RivalTuning tuning;
    const auto layers = core::GameFiles::readConfigLayers("rivals.toml");
    for (const core::GameFiles::ConfigText& layer : layers) {
        RivalTuning changed = tuning;
        try {
            addRivalTuning(changed, layer.text, layer.source);
            tuning = changed;
        } catch (const std::exception& e) {
            core::logWarning(std::string("rivals: ") + e.what());
        }
    }
    if (!layers.empty()) {
        char text[96];
        std::snprintf(text, sizeof text, "rivals: skill %+.2f, catch-up x%.2f, ease-off x%.2f, mistakes x%.2f",
                      double(tuning.skill), double(tuning.catchUp), double(tuning.easeOff), double(tuning.mistakes));
        core::logInfo(text);
    }
    return tuning;
}

} // namespace game
