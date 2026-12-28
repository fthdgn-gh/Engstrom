#include "game/race/race_car.h"

#include "game/race/race_session.h"

#include "assets/car/car_tool_settings.h"
#include "assets/car/collision_shape.h"
#include "core/config_file.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"
#include "game/race/damage_shape.h"

#include <cstdint>
#include <optional>
#include <stdexcept>

namespace game {

PartsData loadPartsData(const std::string& installDir) {
    core::GameFiles files(installDir);
    files.mount("scripts.dat");
    PartsData d;
    for (const char* name : assets::kPartFiles) {
        if (auto text = files.read(name)) assets::addParts(d.catalogue, std::string(text->begin(), text->end()), name);
    }
    for (const core::GameFiles::ModFile& f : core::GameFiles::modFiles("parts")) {
        const auto text = core::GameFiles::readFile(f.path);
        if (!text) continue;
        try {
            assets::addParts(d.catalogue, std::string(text->begin(), text->end()), f.mod + "/parts/" + f.name, f.mod);
        } catch (const std::exception& e) {
            core::logWarning(e.what());
        }
    }
    if (auto defs = assets::loadCarDefs(files)) d.carDefs = std::move(*defs);
    return d;
}

float carCornering(const std::string& car, const assets::CarDynamics& dynamics) {
    // Every layer's table, the port's first: a mod's car-classes.toml sets
    // its own cars (or the game's) without a copy of the rest.
    std::optional<float> found;
    for (const core::GameFiles::ConfigText& layer : core::GameFiles::readConfigLayers("car-classes.toml")) {
        try {
            const toml::table config = core::parseConfig(layer.text, layer.source);
            if (const toml::table* table = config["cornering"].as_table()) {
                for (const auto& [key, value] : *table) {
                    if (core::toLower(std::string(key.str())) != core::toLower(car)) continue;
                    if (auto f = value.value<double>()) found = float(*f);
                }
            }
        } catch (const std::exception& e) {
            core::logWarning(e.what());
        }
    }
    if (found) return *found;
    // Not listed: by which wheels drive (front 0, 1; rear 2, 3).
    bool front = false, rear = false;
    for (const assets::DynamicsWheel& w : dynamics.wheels) {
        if (w.drive == 0) continue;
        (w.id >= 2 ? rear : front) = true;
    }
    return rear && front ? 1.1f : rear ? 0.95f : 1.0f;
}

namespace {

assets::CarDynamics readDynamics(core::GameFiles& files, const std::string& car) {
    const std::string name = "dynamic_" + car + ".txt";
    auto text = files.read(name);
    if (!text) throw std::runtime_error("no " + name + " in scripts.dat");
    return assets::parseCarDynamics(std::string(text->begin(), text->end()), name);
}

// The class, the parts and the wear's bases, on the stock dynamics read.
void fitParts(RaceCar& r, const std::string& car, const FittedParts& parts, const PartsData* data) {
    // A modding tool's DRIVE first: the class follows the driven wheels.
    if (const assets::CarDef* def = data ? data->carDefs.find(car) : nullptr)
        assets::applyDrive(r.dynamics, def->drive);
    r.cornering = carCornering(car, r.dynamics);
    const assets::CarDynamics stock = r.dynamics;
    if (data) {
        const assets::CarDef* def = data->carDefs.find(car);
        applyParts(parts, data->catalogue, def && def->stockTurbo, r.dynamics, r.upgrades);
    }
    r.wearBases = CarWear::bases(stock, r.dynamics);
}

} // namespace

RaceCar loadCarDynamics(const std::string& installDir, const std::string& car, const FittedParts& parts,
                        const PartsData* data) {
    core::GameFiles files(installDir);
    files.mount("scripts.dat");
    RaceCar r;
    r.dynamics = readDynamics(files, car);
    fitParts(r, car, parts, data);
    return r;
}

RaceCar loadRaceCar(const std::string& installDir, const std::string& car, const FittedParts& parts,
                    const PartsData* data) {
    core::GameFiles files(installDir);
    files.mount("scripts.dat");
    files.mount("mesh.dat");  // the shared part meshes (the damage's)
    files.mount("carmesh.dat");
    files.mount("cars/" + car + ".dat");

    RaceCar r;
    r.dynamics = readDynamics(files, car);

    for (const auto& c : r.dynamics.colliders) {
        assets::CollisionShape* shape = c.kind == assets::DynamicsCollider::Kind::Mesh           ? &r.shapes.hull
                                        : c.kind == assets::DynamicsCollider::Kind::MeshCollidee ? &r.shapes.collidee
                                                                                                 : nullptr;
        if (!shape || c.file.empty()) continue;
        if (auto mesh = files.read(core::toLower(c.file))) *shape = assets::parseCollisionShape(*mesh, c.file);
    }
    r.damage = loadDamageShape(files, car);
    fitParts(r, car, parts, data);
    return r;
}

uint32_t driverSeed(const RaceSpecCar& car) {
    uint32_t hash = 2166136261u;  // FNV-1a
    for (const char c : car.car) hash = (hash ^ uint8_t(c)) * 16777619u;
    return ((hash ^ uint32_t(car.driver)) * 16777619u ^ uint32_t(car.member)) * 16777619u;
}

std::vector<RaceEntry> arcadeEntries(const RaceSpec& race, const std::vector<assets::Crew>& crews,
                                     const assets::PartCatalogue* catalogue) {
    // Every Car line in file order, the player's included, as the game does.
    std::vector<RaceEntry> entries;
    std::minstd_rand random(uint32_t(race.number) * 2654435761u + 1u + race.seed * 40503u);
    int horn = 1;
    for (const auto& c : race.cars) {
        RaceEntry e;
        e.car = c.car;
        e.player = c.driver == 0;
        e.driver = c.driver;
        e.member = c.member;
        const assets::CrewDriver* driver = c.driver > 0 ? assets::crewDriver(crews, c.driver, c.member) : nullptr;
        if (driver) {
            e.skill = driver->skill / 100.0f;
            e.aggression = driver->aggression;
            e.driverName = driver->name;
        }
        if (race.crewLooks) {
            random.seed(driverSeed(c));
            horn = 1 + c.member;
        }
        if (catalogue) {
            e.parts = c.partsLevel >= 0 ? randomParts(*catalogue, false, c.partsLevel, random, horn)
                                        : arcadeParts(*catalogue, c.modLevel, random, horn);
        }
        // The player's rims are the race's (CarWheel: a wheels.txt index),
        // in its record's wheel slot as in the game (no effect on the physics).
        if (e.player && race.wheel >= 0) e.parts.slot[size_t(assets::PartCategory::Wheel)] = race.wheel;
        entries.push_back(e);
    }
    return entries;
}

std::vector<assets::Crew> loadCrews(const std::string& installDir) {
    core::GameFiles files(installDir);
    files.mount("scripts.dat");
    auto text = files.read("cmscrews.txt");
    if (!text) return {};
    return assets::parseCrews(std::string(text->begin(), text->end()));
}

int addRaceEntry(RaceSession& session, const RaceEntry& entry, RaceCar car, bool player, const std::string& label) {
    const int index = session.addCar(label.empty() ? entry.car : label, car.dynamics, player, std::move(car.shapes),
                                     entry.skill, entry.driver != 0, car.upgrades, entry.parts);
    session.setDamageShape(index, car.damage);
    session.car(index).wear = CarWear(car.wearBases, entry.parts.tyreWear, entry.parts.brakeWear);
    session.setDriver(index, entry.driver, entry.driverName, entry.member, entry.mate);
    session.car(index).rivalVoice = entry.rivalVoice;
    session.setDriverTraits(index, entry.aggression, car.cornering, entry.skillBonus);
    return index;
}

void tuneCarForRace(physics::Vehicle& v, bool player, float cornering) {
    const int carClass = cornering < 1.0f ? 1 : cornering > 1.0f ? 2 : 0;
    float lg = v.localGravity(), mass = v.mass();
    if (!player) {
        if (mass > 1666.0f) mass = 1666.0f;
        lg *= 1.2f;
    } else if (carClass == 1) {
        lg += 0.05f;
    } else if (carClass == 2) {
        lg -= 0.05f;
    }
    v.tuneForRace(lg, mass);
}

} // namespace game
