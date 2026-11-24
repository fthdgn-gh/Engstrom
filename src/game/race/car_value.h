#pragma once

// What a car is worth: its cardefs VALUE plus its customisation (body kit,
// vinyl, neon and performance parts), as a Show Off's car multiplier reads
// it. docs/formats/car-defs.md, "Car value".

#include "assets/car/car_look.h"
#include "assets/car/performance_parts.h"
#include "assets/frontend/arcade_races.h"
#include "game/race/race_car.h"

#include <string>
#include <vector>

namespace game {

int carValue(int baseValue, const assets::CarLook& look, const FittedParts& parts,
             const assets::PartCatalogue& catalogue);

// The player's car value in an arcade race, dressed as the race dresses it
// (game::arcadeLooks); 0 with no player.
int arcadePlayerValue(const assets::ArcadeRace& race, const std::vector<RaceEntry>& entries, const PartsData& data,
                      const std::string& installDir);

} // namespace game
