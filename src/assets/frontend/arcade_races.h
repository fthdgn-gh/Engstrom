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
    // Custom race only (game::buildCustomRace): every category a part of
    // this level (0 Street .. 2 Competition) in place of the mod level's
    // parts, and the car's colour from the palette (cardefs.txt), -1 none.
    int partsLevel = -1;
    int paint = -1;
    // Custom race only: a colour of its own when `paint` is -1 (the
    // player's car in its arcadecollection.txt colour).
    bool hasColour = false;
    Paint colour;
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
    float aiLevel = 0;
    float aiLevelThrottle = 0.25f;  // a negative AILevel's share on the throttle (a career race's intro: 0.1)
    bool extremeNitro = false;  // a flag on races 71-75: the Extreme Nitrous series
    bool developer = false;     // DevChallenge (races 56-70): the development team's series
    bool hasPaint = false;
    Paint paint;  // the player's car colour (CarColour)
    int decal = 0, wheel = 0;
    float decalColour[3] = {}, wheelColour[3] = {}, neonColour[3] = {};  // 0-1
    uint32_t seed = 0;    // custom race: its draws (parts, dress) vary by it; arcade races 0
    bool career = false;  // a career race's: its cars come with it (TrackSession::Config::entries)
    bool custom = false;  // a custom race's (game::buildCustomRace): no arcade livery or bonnet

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
