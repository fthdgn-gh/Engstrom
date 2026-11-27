#include "game/race/weather.h"

#include "core/config_file.h"
#include "core/game_files.h"
#include "core/text.h"

#include <algorithm>
#include <cstdint>
#include <limits>

namespace game {

namespace {

constexpr float kNever = std::numeric_limits<float>::max();
constexpr float kRainRate = 0.5f;  // intensity a second

} // namespace

std::map<std::string, WeatherPreset> parseWeatherPresets(const std::string& text, const std::string& source) {
    std::map<std::string, WeatherPreset> out;
    for (const auto& [name, node] : core::parseConfig(text, source)) {
        const auto* table = node.as_table();
        if (!table) core::configError(node, source, "expected a [preset]");
        WeatherPreset p;
        p.name = std::string(name.str());
        for (const auto& [key, setting] : *table) {
            const toml::node& value = setting;
            const std::string k = core::toLower(std::string(key.str()));
            const auto text = [&] {
                if (!value.is_string()) core::configError(value, source, k + ": expected a \"name\"");
                return core::configText(value);
            };
            if (k == "atmosphere") {
                p.atmosphere = text();
            } else if (k == "effects") {
                p.effects = text();
            } else if (k == "camera-effects") {
                p.cameraEffects = core::configList(value);
            } else if (k == "ambient") {
                p.ambient = text();
            } else if (k == "wet") {
                if (!value.is_boolean()) core::configError(value, source, "wet: expected true or false");
                p.wet = value.as_boolean()->get();
            } else {
                core::configError(value, source, "unknown key " + k);
            }
        }
        out[core::toLower(p.name)] = p;
    }
    return out;
}

std::map<std::string, WeatherPreset> readWeatherPresets() {
    std::map<std::string, WeatherPreset> out;
    for (const core::GameFiles::ConfigText& layer : core::GameFiles::readConfigLayers("weather.toml")) {
        for (auto& [name, preset] : parseWeatherPresets(layer.text, layer.source)) out[name] = preset;
    }
    return out;
}

Weather::Weather(const assets::AtmosphereFile* atm, uint32_t seed)
    : timer_(kNever), minOn_(kNever), maxOn_(kNever), minOff_(kNever), maxOff_(kNever), random_(seed ? seed : 1) {
    // The defaults, then the keys as the game's atmosphere reader applies
    // them: MinRoadWetness is also the starting
    // wetness, and the rain-on bounds clamp the first burst.
    if (!atm) return;
    if (atm->has("MinRoadWetness")) minWetness_ = wetness_ = atm->number("MinRoadWetness");
    if (atm->has("MaxRoadWetness")) maxWetness_ = atm->number("MaxRoadWetness");
    if (atm->has("RoadWetnessTime")) {
        const float t = atm->number("RoadWetnessTime");
        wettingRate_ = t != 0.0f ? 1.0f / t : 0.0f;
    }
    if (atm->has("MinRainOnTime")) {
        minOn_ = atm->number("MinRainOnTime");
        if (raining_ && timer_ < minOn_) timer_ = minOn_;
    }
    if (atm->has("MaxRainOnTime")) {
        maxOn_ = atm->number("MaxRainOnTime");
        if (raining_ && maxOn_ < timer_) timer_ = maxOn_;
    }
    if (atm->has("MinRainOffTime")) minOff_ = atm->number("MinRainOffTime");
    if (atm->has("MaxRainOffTime")) maxOff_ = atm->number("MaxRainOffTime");
}

float Weather::draw(float low, float high) {
    return (high - low) * float(random_() % 32768) / 32767.0f + low;  // rand() / 32767
}

void Weather::update(float seconds) {
    timer_ -= seconds;
    if (timer_ < 0.0f) {
        raining_ = !raining_;
        timer_ = raining_ ? draw(minOn_, maxOn_) : draw(minOff_, maxOff_);
    }
    rain_ = std::clamp(rain_ + (raining_ ? kRainRate : -kRainRate) * seconds, 0.0f, 1.0f);
    // Up to the minimum, then down to the maximum, in the game's order.
    wetness_ = std::min(std::max(wetness_ + rain_ * wettingRate_ * seconds, minWetness_), maxWetness_);
}

} // namespace game
