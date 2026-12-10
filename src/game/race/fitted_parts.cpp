#include "game/race/fitted_parts.h"

#include <vector>

namespace game {

using assets::PartCategory;

namespace {

constexpr float kNitroBonus = 0.2f;  // : the nitro factor is the part's value plus this
constexpr float kStockTurbo = 1.01f;
constexpr float kGearSliderRange = 0.1f;

} // namespace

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
    // A J1CustomCars gearbox variant, then the gear slider on its ratios:
    // the forward ratios (not reverse, not the final drive).
    if (parts.gearbox > 0) assets::fitGearbox(dynamics, parts.gearbox);
    const float ratio = 1.0f + 2.0f * (parts.gearSlider - 0.5f) * kGearSliderRange;
    for (float& r : dynamics.forwardGearRatios) r *= ratio;
    // A custom spoiler: downforce 1.5 m behind the model's origin; a custom
    // front bumper: less of it 1.5 m ahead (N per (m/s)^2; no extra drag).
    if (parts.customSpoiler) dynamics.airfoils.push_back({{0, 0, -1.5f}, {0, -0.25f, 0}, 0});
    if (parts.customFrontBumper) dynamics.airfoils.push_back({{0, 0, 1.5f}, {0, -0.15f, 0}, 0});
}

} // namespace game
