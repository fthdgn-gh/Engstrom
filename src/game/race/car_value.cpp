#include "game/race/car_value.h"

#include "game/race/car_looks.h"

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

} // namespace game
