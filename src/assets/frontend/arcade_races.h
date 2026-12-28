#pragma once

// Arcade mode's races and unlocks: scripts.dat arcaderaces.txt. Text,
// "Key values..." lines, ';' comments; [Race] n ... [EndRace] blocks and
// [UnlockTracks] n ... [EndUnlock] blocks. Format: docs/formats/game-modes.md.

#include "assets/car/car_defs.h"

#include <cstdint>
#include <string>
#include <vector>

namespace assets {

struct ArcadeRaceCar {
    int driver = 0;    // 0 the player, 1.. opponents (crews listed in the file's header)
    std::string car;   // car id (cars/<id>.dat, dynamic_<id>.txt)
    int modLevel = 0;  // 0 stock .. 3, 4 prototype
    int member = 0;    // the crew's driver: 0 its leader, always so in the game's races
};

struct ArcadeRace {
    int number = 0;
    std::string type;      // Circuit, P2P, Sprint, ShowOff, Speed, PerfectLap, TimedLap
    std::string location;  // a route world without .wld, e.g. "Engstrom_r1"
    int laps = 1;
    std::vector<ArcadeRaceCar> cars;
    std::string time;     // Morning, Afternoon, Evening, Night (any case)
    std::string weather;  // Dry, Wet
    float challenge = 0;  // the target: mph, seconds or a show-off score by type
    float devChallenge = 0;
    // Mph to cross the finish line at (Engstrom's speed sprints; 0: none). Not
    // `challenge`, which the game's own sprints set to 1 and never use.
    float finishSpeed = 0;
    std::string name;  // a challenge's own; the game's races have none
    float aiLevel = 0;
    bool crewLooks = false;     // the opponents in their crews' colours (a mod's races)
    bool extremeNitro = false;  // a flag on races 71-75: the Extreme Nitrous series
    bool elimination = false;   // the last car out every lap, or every eliminationSeconds (a mod's races)
    float eliminationSeconds = 0;
    bool developer = false;  // DevChallenge (races 56-70): the development team's series
    bool hasPaint = false;
    Paint paint;  // the player's car colour (CarColour)
    int decal = 0, wheel = 0;
    float decalColour[3] = {}, wheelColour[3] = {}, neonColour[3] = {};  // 0-1

    const ArcadeRaceCar* player() const;
};

struct ArcadeUnlock {
    int level = 0;
    std::vector<std::string> tracks, bonusTracks;
};

struct ArcadeRaces {
    std::vector<ArcadeRace> races;
    std::vector<ArcadeUnlock> unlocks;

    const ArcadeRace* find(int number) const;
};

// Throws core::ParseError on unknown keys or malformed values.
ArcadeRaces parseArcadeRaces(const std::string& text, const std::string& name);

} // namespace assets
