#include "game/race/weather.h"

#include "core/byte_reader.h"
#include "core/text.h"

#include <algorithm>
#include <limits>
#include <sstream>

namespace game {

namespace {

constexpr float kNever = std::numeric_limits<float>::max();
constexpr float kRainRate = 0.5f;  // intensity a second

} // namespace

std::map<std::string, WeatherPreset> parseWeatherPresets(const std::string& text) {
    const auto trim = [](const std::string& s) {
        const size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
        return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
    };
    std::map<std::string, WeatherPreset> out;
    WeatherPreset* current = nullptr;
    std::istringstream in(text);
    int number = 0;
    for (std::string line; std::getline(in, line);) {
        ++number;
        line = trim(line.substr(0, line.find('#')));
        if (line.empty()) continue;
        const std::string where = "weather.txt line " + std::to_string(number);
        if (line.front() == '[' && line.back() == ']') {
            const std::string name = trim(line.substr(1, line.size() - 2));
            if (name.empty()) throw core::ParseError(where + ": empty preset name");
            current = &out[core::toLower(name)];
            *current = WeatherPreset{};
            current->name = name;
            continue;
        }
        const size_t eq = line.find('=');
        if (eq == std::string::npos || !current) throw core::ParseError(where + ": expected [name] or key = value");
        const std::string key = core::toLower(trim(line.substr(0, eq)));
        const std::string value = trim(line.substr(eq + 1));
        if (key == "atmosphere")
            current->atmosphere = value;
        else if (key == "effects")
            current->effects = value;
        else if (key == "camera-effects") {
            std::istringstream words(value);
            current->cameraEffects.clear();
            for (std::string w; words >> w;) current->cameraEffects.push_back(w);
        } else if (key == "ambient")
            current->ambient = value;
        else if (key == "wet")
            current->wet = core::toLower(value) == "yes";
        else
            throw core::ParseError(where + ": unknown key " + key);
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
