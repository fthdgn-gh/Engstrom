#pragma once

// The rain of a wet race (the level's weather, updated every frame):
// it comes in bursts, on for a time drawn between the atmosphere's
// MinRainOnTime and MaxRainOnTime, off for one between MinRainOffTime and
// MaxRainOffTime; its intensity follows at 0.5 a second, and the road gets
// wetter while it rains (by intensity / RoadWetnessTime a second, between
// MinRoadWetness and MaxRoadWetness; it never dries). Without these keys it
// rains throughout at full intensity on a fully wet road. The wetness is
// the road's look and the wet-road spray; grip comes from the wet surfaces.
// Docs: docs/formats/track.md, "`.atm`: atmosphere".

#include "assets/track/atmosphere.h"

#include <cstdint>
#include <map>
#include <random>
#include <string>
#include <vector>

namespace game {

// A kind of weather (config/weather.toml): the game's Clear and Wet, and
// any a mod adds. Docs: docs/formats/effects.md, "Weather presets".
struct WeatherPreset {
    std::string name;
    std::string atmosphere = "dry";          // <track>_<time>_<this>.atm
    std::string effects = "dry";             // effectsdefs_<this>.txt
    std::vector<std::string> cameraEffects;  // effects that follow the camera
    std::string ambient;                     // a looping sound on the camera; empty: none
    bool wet = false;                        // wet surfaces and road sounds
};

// The presets of config/weather.toml by lower-case name. Throws
// core::ParseError, naming `source`, on an unknown key or a value of the
// wrong type.
std::map<std::string, WeatherPreset> parseWeatherPresets(const std::string& text,
                                                         const std::string& source = "weather.toml");
// The port's weather.toml and the mods' after it: each sets the presets it
// names (a preset named again is replaced whole). Empty when there is none.
std::map<std::string, WeatherPreset> readWeatherPresets();

class Weather {
public:
    // `atm`: the track's atmosphere for the race (null: the defaults).
    explicit Weather(const assets::AtmosphereFile* atm = nullptr, uint32_t seed = 1);

    void update(float seconds);

    bool raining() const { return raining_; }
    float rain() const { return rain_; }        // the rain's intensity, 0..1
    float wetness() const { return wetness_; }  // the road's, 0..1

private:
    float draw(float low, float high);

    bool raining_ = true;
    float timer_;  // s to the next change
    float rain_ = 1, wetness_ = 1;
    float minWetness_ = 1, maxWetness_ = 1, wettingRate_ = 0;
    float minOn_, maxOn_, minOff_, maxOff_;
    std::minstd_rand random_;
};

} // namespace game
