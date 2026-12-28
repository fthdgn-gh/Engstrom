#pragma once

// Loads what a race needs from a car: its physics description
// (scripts.dat dynamic_<car>.txt) with its performance parts applied, and
// the collision meshes that names (cars/<car>.dat). No graphics.

#include "assets/car/car_defs.h"
#include "assets/car/car_dynamics.h"
#include "assets/car/performance_parts.h"
#include "assets/frontend/crews.h"
#include "game/race/car_damage.h"
#include "game/race/car_wear.h"
#include "game/race/fitted_parts.h"
#include "game/race/race_spec.h"
#include "physics/vehicle.h"

#include <string>

namespace game {

struct RaceCar {
    assets::CarDynamics dynamics;   // with the parts applied
    physics::VehicleShapes shapes;  // empty meshes if the archive lacks them
    physics::VehicleUpgrades upgrades;
    DamageShape damage;  // what its deformer registers (RaceSession::setDamageShape)
    // An opponent driving it takes bends at this share of its speed for them
    // (config/car-classes.toml; docs/formats/opponents.md, "Car classes").
    float cornering = 1.0f;
    CarWear::Bases wearBases;  // what its tyre and brake wear write from
};

// What fitting parts needs: the parts and the car definitions (STOCKTURBO).
struct PartsData {
    assets::PartCatalogue catalogue;
    assets::CarDefs carDefs;
};
// From the install's scripts.dat (empty lists for missing files), then the
// parts the enabled mods add (files in their parts/ folder, the game's
// format), after the game's so its part numbers stay. A mod file that
// cannot be read is logged and skipped.
PartsData loadPartsData(const std::string& installDir);

// Throws std::runtime_error when the dynamics file is missing. With `data`,
// `parts` are applied (game::applyParts); without, the car is stock.
RaceCar loadRaceCar(const std::string& installDir, const std::string& car, const FittedParts& parts = {},
                    const PartsData* data = nullptr);
// The same without the collision and damage shapes (their meshes, the
// model, cardefs.txt): what a menu shows of a car (its drive, its bhp)
// needs only its dynamics.
RaceCar loadCarDynamics(const std::string& installDir, const std::string& car, const FittedParts& parts = {},
                        const PartsData* data = nullptr);

// The cars of an arcade race: every Car line in file order, as the game
// makes them (the player's line first in all 75 races). Where each starts
// is RaceSession::placeOnGrid's (the player on the last grid point). The
// viewer and replaycheck both use this, so replays meet the same grid.
// Each opponent is its crew's leader (arcade driver n = crew n), with that
// driver's base skill (cmscrews.txt; docs/formats/opponents.md).
struct RaceEntry {
    std::string car;
    bool player = false;
    int driver = 0;          // the arcade file's driver: 0 the player, 1..8 a crew
    float skill = 1.0f;      // the AI's base skill, 0..1 (1: the player's own car)
    FittedParts parts;       // its performance parts and horn
    std::string driverName;  // the crew's driver (its leader), "" for the player
    float aggression = 50;   // its crew driver's aggression (the crew file's value)
    float skillBonus = 0;    // added to its skill each frame (a career side bet's rival)
    // Its name tag's stakes (docs/formats/opponents.md, "Name tags"): the
    // player's stake on its crew (watching), the side bet's (on the rival's
    // leader); 0 none.
    int betStake = 0, sideBetStake = 0;
    // A career race's: the driver's place in its crew, and its crew-mate
    // number in the player's crew (1..3; 0 none).
    int member = 0, mate = 0;
    bool rivalVoice = false;  // the rival leader who taunts the player (career race speech)
};
// With `catalogue`, every car gets parts by its mod level (game::arcadeParts),
// drawn in grid order from a generator seeded with the race's number (the
// game uses rand(), so its draws differ from race to race); the horns go
// round 1..6 from 1. Without, every car is stock.
std::vector<RaceEntry> arcadeEntries(const RaceSpec& race, const std::vector<assets::Crew>& crews,
                                     const assets::PartCatalogue* catalogue = nullptr);

// The draws of a car that is the same in every race of a crewLooks race's
// kind (its parts, horn and body kit): by its driver, not the race's number.
uint32_t driverSeed(const RaceSpecCar& car);

class RaceSession;
// `entry` into `session`, driving `car`: the car (named `label`, else its
// own name), its damage shape, its driver (crew, name, place in the crew),
// its traits. `player`: the human drives it. The game and the check tools
// all add cars so, so a headless race is the game's race. Returns its index.
int addRaceEntry(RaceSession& session, const RaceEntry& entry, RaceCar car, bool player, const std::string& label = {});

// A car's cornering share for the opponents (config/car-classes.toml, else
// from its driven wheels).
float carCornering(const std::string& car, const assets::CarDynamics& dynamics);
// The race's tuning of a car's own copy of its dynamics, by who drives it
// and its cornering share (the cornering table's class: 0.95 rear-driven,
// 1.1 the four-wheel-drive and turbo cars). The opponents' cars weigh 1.2
// times (LocalGravity) with their mass capped at 1666 kg for gravity; the
// player's rear-driven cars +0.05 LocalGravity, the others of class 2
// -0.05. docs/formats/car-dynamics.md, "The race's tuning".
void tuneCarForRace(physics::Vehicle& v, bool player, float cornering);

// The crews from the install's scripts.dat (empty if the file is missing).
std::vector<assets::Crew> loadCrews(const std::string& installDir);

} // namespace game
