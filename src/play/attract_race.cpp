#include "play/attract_race.h"

#include "core/game_files.h"
#include "core/log.h"
#include "game/career/career_cars.h"
#include "game/career/career_data.h"
#include "game/career/career_race.h"
#include "game/race/car_looks.h"

#include <exception>

namespace play {

namespace {

// The header's race type, as the race files number them (the shipped
// demos are 5: a circuit race).
std::string typeName(int type) {
    switch (type) {
        case 0:
            return "TimedLap";
        case 1:
            return "PerfectLap";
        case 2:
            return "Speed";
        case 4:
            return "ShowOff";
        case 6:
            return "Sprint";
        default:
            return "Circuit";
    }
}

} // namespace

std::unique_ptr<AttractRace> loadAttractRace(const std::string& installDir, int number) {
    const std::string base = installDir + "/attracts/attract" + std::to_string(number);
    const auto hdr = core::GameFiles::readFile(base + ".hdr"), dat = core::GameFiles::readFile(base + ".dat");
    if (!hdr || !dat) {
        core::logWarning("attract demo: no " + base + ".hdr/.dat");
        return nullptr;
    }
    auto race = std::make_unique<AttractRace>();
    try {
        race->file = game::readReplayFile(*hdr, *dat);
    } catch (const std::exception& e) {
        core::logWarning(std::string("attract demo: ") + e.what());
        return nullptr;
    }
    const game::ReplayFile& f = race->file;
    const auto data = game::career::loadCareerData(installDir);
    if (!data) return nullptr;
    game::RaceSpec& spec = race->spec;
    static const char* const kTimes[5] = {"Morning", "Morning", "Afternoon", "Evening", "Night"};
    spec.type = typeName(f.raceType);
    spec.location = f.route;
    spec.laps = f.laps;
    spec.time = kTimes[f.timeOfDay >= 1 && f.timeOfDay <= 4 ? f.timeOfDay : 1];
    spec.weather = f.weather == 2 ? "Wet" : "Dry";
    spec.career = true;  // its cars come with it, as a career race's
    for (const game::career::CarRecord& record : f.cars) {
        const int car = game::career::recordCar(record, *data);
        if (car < 0 || size_t(car) >= data->cars.size()) {
            core::logWarning("attract demo: an unknown car in " + base);
            return nullptr;
        }
        game::RaceEntry entry;
        entry.car = data->cars[size_t(car)].id;
        entry.player = false;
        entry.parts = game::career::recordParts(record, false);
        game::RaceSpecCar specCar;
        specCar.driver = int(race->entries.size()) + 1;
        specCar.car = entry.car;
        spec.cars.push_back(specCar);
        race->entries.push_back(entry);
        race->looks.push_back(game::career::recordLook(record, *data));
    }
    game::markBodyKit(race->entries, race->looks);
    core::logInfo("attract demo: " + base + " (" + f.route + ", " + std::to_string(f.cars.size()) + " cars, " +
                  std::to_string(f.length) + " s)");
    return race;
}

} // namespace play
