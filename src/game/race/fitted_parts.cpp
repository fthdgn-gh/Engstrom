#include "game/race/fitted_parts.h"

#include <vector>

namespace game {

using assets::PartCategory;

namespace {

constexpr float kNitroBonus = 0.2f;  // : the nitro factor is the part's value plus this
constexpr float kStockTurbo = 1.01f;
constexpr float kGearSliderRange = 0.1f;
constexpr float kFullTank = 15.0f;

// A random index into `list`, among the parts of `level` when there are any
// (level -1: all of them).
int pickOfLevel(const std::vector<assets::PerformancePart>& list, int level, std::minstd_rand& random) {
    std::vector<int> ofLevel;
    for (size_t i = 0; i < list.size(); ++i) {
        if (level < 0 || list[i].level == level) ofLevel.push_back(int(i));
    }
    if (ofLevel.empty()) return int(random() % list.size());
    return ofLevel[size_t(random() % ofLevel.size())];
}

} // namespace

FittedParts randomParts(const assets::PartCatalogue& catalogue, bool best, int level, std::minstd_rand& random,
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
            pick = pickOfLevel(list, level, random);
        }
        parts.slot[size_t(c)] = pick;
    }
    // The wheels are drawn again, from all of them (they only change looks).
    const auto& wheels = catalogue.of(PartCategory::Wheel);
    if (!wheels.empty()) parts.slot[size_t(PartCategory::Wheel)] = int(random() % wheels.size());
    parts.nitroTank = kFullTank;
    parts.horn = hornCounter;
    hornCounter = hornCounter % 6 + 1;
    return parts;
}

FittedParts arcadeParts(const assets::PartCatalogue& catalogue, int modLevel, std::minstd_rand& random,
                        int& hornCounter) {
    if (modLevel <= 0) return {};
    return randomParts(catalogue, modLevel >= 4, modLevel >= 4 ? -1 : modLevel, random, hornCounter);
}

void applyParts(const FittedParts& parts, const assets::PartCatalogue& catalogue, bool stockTurbo,
                assets::CarDynamics& dynamics, physics::VehicleUpgrades& upgrades) {
    const auto value = [&](PartCategory c, float stock) {
        const assets::PerformancePart* p = catalogue.find(c, parts[c]);
        return p ? p->value : stock;
    };
    // Nitro: the factor while it fires, and the tank.
    if (parts[PartCategory::Nitro] >= 0) {
        upgrades.nitroTorque = value(PartCategory::Nitro, 1.0f) + kNitroBonus;
        upgrades.nitroAmount = parts.nitroTank;
    }
    // Turbo: full boost's torque factor.
    upgrades.turbo = parts[PartCategory::Turbo] >= 0 ? value(PartCategory::Turbo, 1.0f)
                     : stockTurbo                    ? kStockTurbo
                                                     : 1.0f;
    // Brakes: every wheel's.
    const float brakes = value(PartCategory::Brake, 1.0f);
    for (assets::DynamicsWheel& w : dynamics.wheels) w.brakeMu *= brakes;
    // Suspension: the tyres' springs (the damping follows the stiffness when
    // the car is built, 2 x ratio x sqrt(k m), as the game recomputes it);
    // tyres: their lateral grip (the combined-slip constant follows too).
    const float springs = value(PartCategory::Suspension, 1.0f);
    const float grip = value(PartCategory::Tyre, 1.0f);
    for (assets::DynamicsContact& c : dynamics.contacts) {
        if (c.kind != assets::DynamicsContact::Kind::Tyre) continue;
        c.stiffness *= springs;
        c.lateralMu *= grip;
    }
    // The engine: exhaust, induction and the chip.
    dynamics.maxTorque *= value(PartCategory::Exhaust, 1.0f) * value(PartCategory::Induction, 1.0f) * parts.chip;
    // The gear slider: the forward ratios (not reverse, not the final drive).
    const float ratio = 1.0f + 2.0f * (parts.gearSlider - 0.5f) * kGearSliderRange;
    for (float& r : dynamics.forwardGearRatios) r *= ratio;
}

} // namespace game
