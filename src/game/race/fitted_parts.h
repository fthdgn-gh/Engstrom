#pragma once

// The performance parts a car has and what they do to its physics
// (docs/formats/car-dynamics.md, "Upgrades"). The game keeps a
// record per car: one part slot per category, the gear and
// chip sliders, the nitro tank and the horn. When a race makes the car, the
// parts are applied to the car's own copy of its dynamics.

#include "assets/car/car_dynamics.h"
#include "assets/car/performance_parts.h"
#include "physics/vehicle.h"

#include <array>
#include <random>

namespace game {

struct FittedParts {
    std::array<int, assets::kPartCategories> slot;  // index into the category's list; -1 stock
    float gearSlider = 0.5f;                        // 0..1: forward ratios x 0.9..1.1
    float chip = 1.0f;                              // engine torque factor, 0.95..1.05
    float nitroTank = 0.0f;
    int horn = 1;  // carhorn<n>

    FittedParts() { slot.fill(-1); }
    int operator[](assets::PartCategory c) const { return slot[size_t(c)]; }
};

// Random parts, for every category: with `best` the first Prototype part
// (else the category's last); otherwise one of the parts of `level` (0..3),
// any part when the category has none of that level or with level -1. The
// wheels are picked again from all of them. Fills the tank (15) and takes
// the next horn of `hornCounter` (1..6 in turn). `random` is the race's own
// generator, so a race can be run again.
FittedParts randomParts(const assets::PartCatalogue& catalogue, bool best, int level, std::minstd_rand& random,
                        int& hornCounter);

// An arcade race's car: mod level 0 stock, 1..3 parts of that
// level (Sports, Competition, Prototype), 4 the best.
FittedParts arcadeParts(const assets::PartCatalogue& catalogue, int modLevel, std::minstd_rand& random,
                        int& hornCounter);

// Applies `parts` to a car's dynamics and engine upgrades:
// brakes, suspension springs, engine torque (exhaust, induction, chip),
// tyre grip, gear ratios, turbo and nitro. `stockTurbo`: the car's
// cardefs STOCKTURBO (a turbo of 1.01 without a turbo part). Custom
// spoilers' and bumpers' downforce is not ported.
void applyParts(const FittedParts& parts, const assets::PartCatalogue& catalogue, bool stockTurbo,
                assets::CarDynamics& dynamics, physics::VehicleUpgrades& upgrades);

} // namespace game
