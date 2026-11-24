#pragma once

// How an arcade race dresses its cars (docs/formats/car-defs.md, "Visual
// parts"): every car with a mod level gets a random body kit, vinyl, neon,
// tint and ride height (the game's part randomiser), its rims and exhaust from its
// fitted parts; the opponents a colour from the palette, the player the
// race's own livery (arcaderaces.txt CarColour, CarDecal, CarWheel,
// CarNeon) and a bonnet by the race's number.

#include "assets/car/car_defs.h"
#include "assets/car/car_look.h"
#include "assets/car/performance_parts.h"
#include "assets/frontend/arcade_races.h"
#include "game/race/race_car.h"

#include <array>
#include <string>
#include <vector>

namespace game {

// cardefs.txt's colour lists the randomiser picks from.
struct LookTables {
    std::vector<std::array<float, 3>> neon, decal;  // RGB 0..255
};
LookTables loadLookTables(const std::string& installDir);

// One look per entry, in the entries' order (game::arcadeEntries).
std::vector<assets::CarLook> arcadeLooks(const assets::ArcadeRace& race, const std::vector<RaceEntry>& entries,
                                         const assets::CarDefs& defs, const assets::PartCatalogue& catalogue,
                                         const LookTables& tables);

} // namespace game
