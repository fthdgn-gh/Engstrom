#include "play/race_setup.h"

#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"
#include "game/race/race_track.h"
#include "platform/platform.h"

namespace play {

std::string timeOfDay(const game::RaceSpec& race) {
    const std::string time = core::toLower(race.time);
    return time == "morning" ? "morn" : time == "evening" ? "eve" : time == "night" ? "night" : "noon";
}

game::WeatherPreset weatherPreset(const std::string& name, bool wet) {
    game::WeatherPreset preset;
    preset.name = wet ? "Wet" : "Clear";
    preset.atmosphere = preset.effects = wet ? "wet" : "dry";
    preset.wet = wet;
    if (const auto presets = game::readWeatherPresets(); !presets.empty()) {
        const std::string wanted = core::toLower(name.empty() ? preset.name : name);
        const auto it = presets.find(wanted);
        if (it != presets.end()) {
            preset = it->second;
        } else {
            core::logWarning("no weather preset " + wanted + " in weather.toml");
        }
    } else {
        core::logWarning("no config/weather.toml: the game's Clear and Wet without their camera effects");
    }
    core::logInfo("weather: " + preset.name);
    if (core::diagnosticsOn()) {
        if (const std::string memory = platform::memoryNote(); !memory.empty())
            core::logDiagnostic("race setup: " + memory);
    }
    return preset;
}

bool arcadeRaceConfig(const std::string& installDir, const game::RaceSpec& race, int number,
                      TrackSession::Config& out) {
    const auto location = game::findRoute(installDir, race.location);
    // A watched career race has no player car: its first car stands in
    // where one car is wanted (the entries say who drives).
    const game::RaceSpecCar* player = race.player();
    if (!player && !race.cars.empty()) player = &race.cars.front();
    if (!location || !player) {
        core::logWarning("arcade race " + std::to_string(number) + ": no route " + race.location);
        return false;
    }
    out.gameDir = installDir;
    out.track = location->track;
    out.route = size_t(location->route);
    out.timeOfDay = timeOfDay(race);
    out.weather = weatherPreset("", core::toLower(race.weather) == "wet");
    out.wet = out.weather.wet;
    out.car = player->car;
    out.paint = race.hasPaint ? &race.paint : nullptr;
    out.freeRoam = race.freeRoam;
    out.driving = true;
    out.race = &race;
    out.raceNumber = number;
    return true;
}

} // namespace play
