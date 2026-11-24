#include "startup.h"

#include "core/dat_archive.h"
#include "core/game_files.h"
#include "core/layers.h"
#include "core/log.h"
#include "core/text.h"
#include "game/race/race_track.h"
#include "platform/platform.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace fs = std::filesystem;

namespace viewer {

std::string resolveGameFolder(const std::string& given) {
    const std::string settings = platform::settingsFolder();
    const fs::path remembered = settings.empty() ? fs::path() : fs::path(settings) / "game-folder.txt";
    std::string folder = given;
    if (folder.empty() && !remembered.empty()) {
        std::ifstream in(remembered);
        std::getline(in, folder);
    }
    if (folder.empty()) throw std::runtime_error("no game folder: give the Juiced install once with --game DIR");
    folder = fs::absolute(fs::path(folder)).lexically_normal().string();
    if (!fs::exists(fs::path(folder) / "scripts.dat")) {
        throw std::runtime_error("no Juiced install in " + folder + " (no scripts.dat)");
    }
    if (!given.empty() && !remembered.empty()) {
        std::ofstream out(remembered);
        out << folder << "\n";
        if (out) core::logInfo("game folder " + folder + " remembered in " + remembered.string());
    }
    return folder;
}

void setupLayers(const Options& o, const char* argv0) {
    core::Layers layers;
    layers.portDir = fs::absolute(fs::path(argv0).parent_path()).string();
    if (o.mods) {
        const std::string dir = o.modsDir.empty() ? (fs::path(layers.portDir) / "mods").string() : o.modsDir;
        std::vector<std::string> warnings;
        layers.mods = core::findMods(dir, &warnings);
        for (const std::string& w : warnings) core::logWarning("mods: " + w);
        for (const core::Mod& m : layers.mods) {
            core::logInfo("mod: " + m.name + (m.version.empty() ? "" : " " + m.version) + " (" + m.id + ")");
        }
    }
    core::setLayers(std::move(layers));
}

void setupRace(Options& o, RaceSetup& setup) {
    if (o.mode == Mode::Replay) {
        std::string error;
        setup.replay = game::Replay::load(o.replay, &error);
        if (!setup.replay) throw std::runtime_error(error);
        o.arcade = setup.replay->race;
        core::logInfo("replay " + o.replay + ": race " + std::to_string(setup.replay->race) + ", " +
                      std::to_string(int(setup.replay->seconds())) + " s of input");
    }
    if (o.arcade <= 0) return;

    core::GameFiles scripts(o.gameDir);
    scripts.mount("scripts.dat");
    auto text = scripts.read("arcaderaces.txt");
    if (!text) throw std::runtime_error("no arcaderaces.txt in scripts.dat");
    setup.races = assets::parseArcadeRaces(std::string(text->begin(), text->end()), "arcaderaces.txt");

    // The race's location (a route world, e.g. "Engstrom_r1") names a route
    // of one of the tracks.
    const assets::ArcadeRace* race = setup.races.find(o.arcade);
    if (!race) throw std::runtime_error("no arcade race " + std::to_string(o.arcade));
    const assets::ArcadeRaceCar* player = race->player();
    if (!player) throw std::runtime_error("arcade race " + std::to_string(o.arcade) + " has no player car");
    const auto location = game::findRoute(o.gameDir, race->location);
    if (!location) throw std::runtime_error("no track has the route " + race->location);
    o.track = location->track;
    o.route = location->route;
    o.car = player->car;
    const std::string time = core::toLower(race->time);
    o.timeOfDay = time == "morning" ? "morn" : time == "evening" ? "eve" : time == "night" ? "night" : "noon";
    o.wet = core::toLower(race->weather) == "wet";
    setup.race = race;

    std::string field;
    for (const auto& c : race->cars) field += " " + c.car + (c.driver == 0 ? " (you)" : "");
    core::logInfo("arcade race " + std::to_string(o.arcade) + ": " + race->type + " at " + race->location + " (" +
                  o.track + "), " + std::to_string(race->laps) + " laps, " + race->time + ", " + race->weather + ";" +
                  field);
}

game::WeatherPreset chooseWeather(Options& o) {
    game::WeatherPreset preset;
    preset.name = o.wet ? "Wet" : "Clear";
    preset.atmosphere = preset.effects = o.wet ? "wet" : "dry";
    preset.wet = o.wet;
    if (const auto text = core::GameFiles::readConfig("weather.txt")) {
        const auto presets = game::parseWeatherPresets(std::string(text->begin(), text->end()));
        const std::string wanted = core::toLower(o.weather.empty() ? preset.name : o.weather);
        const auto it = presets.find(wanted);
        if (it != presets.end()) {
            preset = it->second;
        } else {
            core::logWarning("no weather preset " + wanted + " in weather.txt");
        }
    } else {
        core::logWarning("no config/weather.txt: the game's Clear and Wet without their camera effects");
    }
    o.wet = preset.wet;
    core::logInfo("weather: " + preset.name);
    return preset;
}

std::vector<std::string> listCars(const std::string& installDir) {
    std::vector<std::string> cars;
    for (const auto& entry : fs::directory_iterator(fs::path(installDir) / "cars")) {
        const std::string name = core::toLower(entry.path().stem().string());
        if (core::toLower(entry.path().extension().string()) != ".dat" || name.find("_ui") != std::string::npos) {
            continue;
        }
        if (core::DatArchive(entry.path().string()).contains("models\\" + name + "_stock.boh")) cars.push_back(name);
    }
    std::sort(cars.begin(), cars.end());
    return cars;
}

} // namespace viewer
