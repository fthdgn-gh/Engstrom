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
#include <cstdint>
#include <random>
#include <vector>

namespace game {

struct FittedParts {
    std::array<int, assets::kPartCategories> slot;  // index into the category's list; -1 stock
    float gearSlider = 0.5f;                        // 0..1: forward ratios x 0.9..1.1
    float chip = 1.0f;                              // engine torque factor, 0.95..1.05
    float nitroTank = 0.0f;
    // The car's tyre and brake wear as it comes to the race (game::CarWear;
    // a career car's own, else 0).
    float tyreWear = 0.0f, brakeWear = 0.0f;
    int horn = 1;     // carhorn<n>
    int gearbox = 0;  // J1CustomCars' gearbox variant fitted (0 the car's own)
    // A custom spoiler and front bumper (a look's slots 3 and 0 past the
    // STANDARD part): downforce (applyParts; game::markBodyKit sets them).
    bool customSpoiler = false, customFrontBumper = false;

    FittedParts() { slot.fill(-1); }
    int operator[](assets::PartCategory c) const { return slot[size_t(c)]; }
};

// Random parts, for every category: with `best` the first Prototype part
// (else the category's last); otherwise one of the parts of `level` (0..3),
// any part when the category has none of that level or with level -1. The
// wheels are picked again from all of them. Fills the tank (15) and takes
// the next horn of `hornCounter` (1..6 in turn). `random` is any generator
// of unsigned draws (a race's own, or the career's core::CrtRandom).
template <class Random>
FittedParts randomParts(const assets::PartCatalogue& catalogue, bool best, int level, Random& random, int& hornCounter);

// An arcade race's car: mod level 0 stock, 1..3 parts of that
// level (Sports, Competition, Prototype), 4 the best.
FittedParts arcadeParts(const assets::PartCatalogue& catalogue, int modLevel, std::minstd_rand& random,
                        int& hornCounter);

// Applies `parts` to a car's dynamics and engine upgrades:
// brakes, suspension springs, engine torque (exhaust, induction, chip),
// tyre grip, gear ratios, turbo and nitro. `stockTurbo`: the car's
// cardefs STOCKTURBO (a turbo of 1.01 without a turbo part). A custom
// spoiler or front bumper adds its downforce airfoil.
void applyParts(const FittedParts& parts, const assets::PartCatalogue& catalogue, bool stockTurbo,
                assets::CarDynamics& dynamics, physics::VehicleUpgrades& upgrades);

namespace detail {
// A random index into `list`, among the parts of `level` when there are any
// (level -1: all of them).
template <class Random>
int pickOfLevel(const std::vector<assets::PerformancePart>& list, int level, Random& random) {
    int matching = 0;
    for (const auto& p : list) matching += level < 0 || p.level == level ? 1 : 0;
    if (matching == 0) return int(uint32_t(random()) % uint32_t(list.size()));
    int pick = int(uint32_t(random()) % uint32_t(matching));
    for (size_t i = 0; i < list.size(); ++i) {
        if (level >= 0 && list[i].level != level) continue;
        if (pick-- == 0) return int(i);
    }
    return 0;
}
inline constexpr float kFullTank = 15.0f;
} // namespace detail

template <class Random>
FittedParts randomParts(const assets::PartCatalogue& catalogue, bool best, int level, Random& random,
                        int& hornCounter) {
    FittedParts parts;
    for (int c = 0; c < assets::kPartCategories; ++c) {
        const auto& list = catalogue.parts[size_t(c)];
        if (list.empty()) continue;
        int pick = 0;
        if (best) {
            pick = int(list.size()) - 1;
            for (size_t i = 0; i < list.size(); ++i) {
                if (list[i].level == 3) {
                    pick = int(i);
                    break;
                }
            }
        } else {
            pick = detail::pickOfLevel(list, level, random);
        }
        parts.slot[size_t(c)] = pick;
    }
    // The wheels are drawn again, from all of them (they only change looks).
    const auto& wheels = catalogue.of(assets::PartCategory::Wheel);
    if (!wheels.empty())
        parts.slot[size_t(assets::PartCategory::Wheel)] = int(uint32_t(random()) % uint32_t(wheels.size()));
    parts.nitroTank = detail::kFullTank;
    parts.horn = hornCounter;
    hornCounter = hornCounter % 6 + 1;
    return parts;
}

} // namespace game
