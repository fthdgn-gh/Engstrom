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

// A car's power as the game shows it, in bhp (docs/formats/car-dynamics.md,
// "Power"): the peak of torque curve x `turbo` x MaxTorque x engine speed
// over a 250 rpm sweep, scaled and truncated. `dynamics` carry their parts.
int carBhp(const assets::CarDynamics& dynamics, float turbo);
// The same as a car record keeps it: the power less a half, not truncated
// (the career's classes truncate it).
float carPower(const assets::CarDynamics& dynamics, float turbo);

// The bhp the race list shows for an arcade race's player car: its parts as
// the list builds the car (mod level 1..3 gives parts one level below the
// race's own: Street, Sports, Competition; 4 the best). 0 with no player
// or no dynamics.
int arcadePreviewBhp(const assets::ArcadeRace& race, const PartsData& data, const std::string& installDir);

} // namespace game
