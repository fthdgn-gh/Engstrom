#pragma once

// What a race is run from: its type, route, laps, time and weather, its cars
// (and how they are dressed and tuned), the challenge target and the
// opponents' level. An arcade race makes one from its arcaderaces.txt entry
// (raceSpec), a custom race from the player's choices (buildCustomRace), a
// career race from its event and grid.

#include "assets/car/car_defs.h"
#include "assets/frontend/arcade_races.h"

#include <cstdint>
#include <string>
#include <vector>

namespace game {

struct RaceSpecCar {
    int driver = 0;    // 0 the player, 1.. opponents (crew n's leader)
    std::string car;   // car id (cars/<id>.dat, dynamic_<id>.txt)
    int modLevel = 0;  // 0 stock .. 3, 4 prototype
    int member = 0;    // the crew's driver (0 its leader)
    // Every category a part of this level (0 Street .. 2 Competition) in
    // place of the mod level's parts (a custom race's), and the car's colour
    // from the palette (cardefs.txt), -1 none.
    int partsLevel = -1;
    int paint = -1;
    // A colour of its own when `paint` is -1 (a custom race's car in its
    // arcadecollection.txt colour).
    bool hasColour = false;
    assets::Paint colour;
    // Its HUD colours, a [DialColour] of cardefs.txt (a custom race's car
    // repainted on the car screen); -1: the car record's own.
    int dialColour = -1;
};

struct RaceSpec {
    int number = 0;        // the arcade race's number (its draws and livery follow it); 0 others
    std::string type;      // Circuit, P2P, Sprint, ShowOff, Speed, PerfectLap, TimedLap
    std::string location;  // a route world without .wld, e.g. "Engstrom_r1"
    int laps = 1;
    std::vector<RaceSpecCar> cars;
    std::string time;               // Morning, Afternoon, Evening, Night (any case)
    std::string weather;            // Dry, Wet
    float challenge = 0;            // the target: mph, seconds or a show-off score by type
    float finishSpeed = 0;          // a speed sprint's: mph to cross the line at (0: none)
    float aiLevel = 0;              // hundredths of skill
    float aiLevelThrottle = 0.25f;  // a negative AILevel's share on the throttle (a career race's intro: 0.1)
    // The opponents in their crews' colours, every car (the player's too) with
    // the same parts and body kit in each such race.
    bool crewLooks = false;
    bool extremeNitro = false;  // the Extreme Nitrous series' cars
    // The player's car's livery (an arcade race's CarColour, CarDecal,
    // CarWheel, CarNeon).
    bool hasPaint = false;
    assets::Paint paint;
    int decal = 0, wheel = 0;
    float decalColour[3] = {}, wheelColour[3] = {}, neonColour[3] = {};  // 0-1
    // An elimination (docs/port/elimination.md): the last car is out at the end
    // of every lap, or (eliminationSeconds > 0) each time that long has passed.
    bool elimination = false;
    float eliminationSeconds = 0;
    uint32_t seed = 0;      // a custom race's: its draws (parts, dress) vary by it; arcade races 0
    bool custom = false;    // a custom race's (game::buildCustomRace): no arcade livery or bonnet
    bool freeRoam = false;  // a SOLO run over the whole district (docs/port/free-roam.md)
    bool career = false;    // a career race's: its cars come with it (play::TrackSession::Config::entries)

    // A Sprint run in heats for points (a speed sprint is one run alone).
    bool heats() const { return type == "Sprint" && finishSpeed <= 0.0f; }

    const RaceSpecCar* player() const;
};

// An arcade race as it is run.
RaceSpec raceSpec(const assets::ArcadeRace& race);

} // namespace game
