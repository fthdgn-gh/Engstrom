#include "game/race/elimination.h"

#include "core/config_file.h"
#include "core/game_files.h"
#include "core/log.h"

namespace game {

void addEliminationSettings(EliminationSettings& to, const std::string& text, const std::string& source) {
    constexpr int64_t kRarest = 100;
    for (const auto& [name, node] : core::parseConfig(text, source)) {
        const toml::node& value = node;
        const std::string key(name.str());
        if (key == "custom_race") {
            const auto on = value.value_exact<bool>();
            if (!on) core::configError(value, source, "custom_race: expected true or false");
            to.customRace = *on;
        } else if (key == "hosting") {
            const auto on = value.value_exact<bool>();
            if (!on) core::configError(value, source, "hosting: expected true or false");
            to.hosting = *on;
        } else if (key == "career") {
            const auto oneIn = value.value_exact<int64_t>();
            if (!oneIn || *oneIn < 0 || *oneIn > kRarest)
                core::configError(value, source, "career: expected 0 (none) to 100 (one race in 100)");
            to.career = int(*oneIn);
        } else {
            core::configError(value, source, "unknown key " + key);
        }
    }
}

EliminationSettings readEliminationSettings() {
    EliminationSettings settings;
    for (const core::GameFiles::ConfigText& layer : core::GameFiles::readConfigLayers("elimination.toml")) {
        EliminationSettings with = settings;
        try {
            addEliminationSettings(with, layer.text, layer.source);
            settings = with;
        } catch (const std::exception& e) {
            core::logWarning(e.what());
        }
    }
    return settings;
}

} // namespace game
