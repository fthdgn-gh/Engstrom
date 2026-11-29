#include "game/race/car_value.h"

#include "game/race/car_looks.h"
#include "game/race/fitted_parts.h"

#include <algorithm>
#include <cmath>

namespace game {

namespace {

constexpr int kSlotStep = 500;  // a custom visual part: (index + 3) x this
constexpr int kSlotOffset = 3;
constexpr int kLastIndex = 126;  // above: "none"
constexpr int kNeonIndex = 1;    // fitted neon's index in its slot
constexpr float kLeastValue = 199.0f;

// A visual slot's worth: nothing for an unset slot (-1), the stock part
// (index 0) or none (127); else by its place in the slot's list.
float slotWorth(int index) {
    return index >= 1 && index <= kLastIndex ? float((index + kSlotOffset) * kSlotStep) : 0.0f;
}

} // namespace

int carValue(int baseValue, const assets::CarLook& look, const FittedParts& parts,
             const assets::PartCatalogue& catalogue) {
    float value = float(baseValue);
    for (int index : look.slots) value += slotWorth(index);
    value += slotWorth(look.neon ? kNeonIndex : assets::CarLook::kStock);
    for (int c = 0; c < assets::kPartCategories; ++c) {
        if (const assets::PerformancePart* part = catalogue.find(assets::PartCategory(c), parts.slot[size_t(c)]))
            value += float(part->cost);
    }
    return int(std::lround(std::max(value, kLeastValue)));
}

int arcadePlayerValue(const assets::ArcadeRace& race, const std::vector<RaceEntry>& entries, const PartsData& data,
                      const std::string& installDir) {
    const std::vector<assets::CarLook> looks =
        arcadeLooks(race, entries, data.carDefs, data.catalogue, loadLookTables(installDir));
    for (size_t i = 0; i < entries.size() && i < looks.size(); ++i) {
        if (!entries[i].player) continue;
        const assets::CarDef* def = data.carDefs.find(entries[i].car);
        return carValue(def ? def->value : 0, looks[i], entries[i].parts, data.catalogue);
    }
    return 0;
}

float carPower(const assets::CarDynamics& dynamics, float turbo) {
    // The engine speed runs from the curve's first point to its last in
    // 250 rpm steps; at each, the curve (linear between its points, as the
    // physics has it) x turbo x MaxTorque x speed (rad/s) x 2.8 is the power.
    const std::vector<float>& rpms = dynamics.torqueCurveRpm;
    const std::vector<float>& factors = dynamics.torqueCurveFactor;
    const size_t n = std::min(rpms.size(), factors.size());
    if (n == 0) return 0.0f;
    const auto curve = [&](float rpm) {
        if (rpm <= rpms[0]) return factors[0];
        for (size_t i = 0; i + 1 < n; ++i) {
            if (rpm > rpms[i + 1]) continue;
            const float span = rpms[i + 1] - rpms[i];
            return span != 0.0f ? factors[i] + (factors[i + 1] - factors[i]) * (rpm - rpms[i]) / span : factors[i];
        }
        return factors[n - 1];
    };
    constexpr float kRadiansPerRpm = 0.10471976f, kStep = 250.0f, kScale = 2.8f, kToBhp = 0.00048103448f;
    float best = 0.0f;
    for (float rpm = rpms[0]; rpm < rpms[n - 1]; rpm += kStep) {
        const float w = rpm * kRadiansPerRpm;
        best = std::max(best, curve(rpm) * turbo * dynamics.maxTorque * w * kScale);
    }
    // Stored less a half.
    return best * kToBhp - 0.5f;
}

int carBhp(const assets::CarDynamics& dynamics, float turbo) {
    return std::max(0, int(carPower(dynamics, turbo)));  // shown truncated
}

int arcadePreviewBhp(const assets::ArcadeRace& race, const PartsData& data, const std::string& installDir) {
    const assets::ArcadeRaceCar* player = race.player();
    if (!player) return 0;
    // Every part of a level has the same effect on the engine (exhausts,
    // induction and turbos), so which one the draw gives does not change
    // the number.
    FittedParts parts;
    if (player->modLevel >= 1) {
        std::minstd_rand random(1);
        int horn = 1;
        parts = randomParts(data.catalogue, player->modLevel >= 4, player->modLevel >= 4 ? -1 : player->modLevel - 1,
                            random, horn);
    }
    try {
        const RaceCar car = loadRaceCar(installDir, player->car, parts, &data);
        return carBhp(car.dynamics, car.upgrades.turbo);
    } catch (const std::exception&) {
        return 0;
    }
}

} // namespace game
