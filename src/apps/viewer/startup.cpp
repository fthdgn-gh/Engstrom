#include "startup.h"

#include "play/race_setup.h"

#include "assets/car/car_package.h"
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

void setupLayers(const Options& o, const char* argv0) {
    core::Layers layers;
    layers.portDir = fs::absolute(fs::path(argv0).parent_path()).string();
    if (o.mods) {
        const std::string dir = o.modsDir.empty() ? (fs::path(layers.portDir) / "mods").string() : o.modsDir;
        core::Layers base;
        base.portDir = layers.portDir;
        core::setLayers(std::move(base));
        assets::importCarPackages(dir, nullptr);  // .j1car packages first (assets/car/car_package.h)
        std::vector<std::string> warnings;
        layers.mods = core::findMods(dir, &warnings);
        for (const std::string& w : warnings) core::logWarning("mods: " + w);
        for (const core::Mod& m : layers.mods) {
            core::logInfo("mod: " + m.name + (m.version.empty() ? "" : " " + m.version) + " (" + m.id + ")");
        }
        // The player's music/ and sounds/ beside mods/, as the game's.
        layers.userDir = (fs::absolute(fs::path(dir)).parent_path() / "").u8string();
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
    setup.spec = game::raceSpec(*race);
    o.timeOfDay = play::timeOfDay(setup.spec);
    o.wet = core::toLower(race->weather) == "wet";
    setup.race = race;

    std::string field;
    for (const auto& c : race->cars) field += " " + c.car + (c.driver == 0 ? " (you)" : "");
    core::logInfo("arcade race " + std::to_string(o.arcade) + ": " + race->type + " at " + race->location + " (" +
                  o.track + "), " + std::to_string(race->laps) + " laps, " + race->time + ", " + race->weather + ";" +
                  field);
}

game::WeatherPreset chooseWeather(Options& o) {
    const game::WeatherPreset preset = play::weatherPreset(o.weather, o.wet);
    o.wet = preset.wet;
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
