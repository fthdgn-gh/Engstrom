#include "assets/effects/surface_effects.h"

#include "core/text.h"

#include <sstream>

namespace assets {

std::vector<SurfaceEffects> parseSurfaceEffects(const std::string& text) {
    std::vector<SurfaceEffects> out;
    std::istringstream lines(text);
    bool inBlock = false;
    for (std::string line; std::getline(lines, line);) {
        std::istringstream words(line);
        std::string key, value;
        if (!(words >> key) || key[0] == ';') continue;
        words >> value;
        const std::string upper = core::toUpper(key);
        if (upper == "[BEGINSURFACEEFFECT]") {
            out.push_back({value, {}});
            inBlock = true;
        } else if (upper == "[ENDSURFACEEFFECT]") {
            inBlock = false;
        } else if (inBlock && !value.empty()) {
            out.back().effects[upper] = value;
        }
    }
    return out;
}

} // namespace assets
