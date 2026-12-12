#include "game/career/career_styling.h"

#include "core/crt_random.h"
#include "core/layers.h"
#include "core/text.h"

#include <map>

namespace game::career {

int bodyKitPrice(int entry, int fitted) {
    if (entry == kNoPart) return 500;
    if (entry == fitted) return 0;
    if (entry <= 0) return 500;
    return 500 * (entry + 3) + 500;
}

int decalPrice(int entry) {
    if (entry == kNoPart) return 0;
    if (entry == 0) return 12000;
    if (entry <= 14) return 1000;
    if (entry < 23) return 5000;
    return 9000;
}

namespace {

// The brands drawn for CUSTOM lines without one, in cardefs order (the
// game draws them as it loads the file; Open: the generator's state then,
// taken as the runtime's first draws). A line of no visual slot (the
// cardefs' WMIR_L / WMIR_R) is skipped before its draw.
bool isVisualSlot(const std::string& name) {
    for (const char* slot : assets::kVisualSlotNames) {
        if (core::toLower(name) == core::toLower(slot)) return true;
    }
    return false;
}

const std::map<const assets::CarPart*, std::string>& drawnBrands(const CareerData& data) {
    static std::map<const assets::CarPart*, std::string> brands;
    static const CareerData* drawnFor = nullptr;
    static unsigned drawnIn = 0;  // (new data after the mods change may sit where the old was)
    if (drawnFor != &data || drawnIn != core::layersGeneration()) {
        drawnIn = core::layersGeneration();
        brands.clear();
        core::CrtRandom random;
        for (const assets::CarDef& def : data.parts->carDefs.cars) {
            for (const assets::CarPart& p : def.customParts) {
                if (!p.brand.empty() || !isVisualSlot(p.slot)) continue;
                brands[&p] = random.below(3) == 2 ? "NUUK" : "AERO";
            }
        }
        drawnFor = &data;
    }
    return brands;
}

} // namespace

std::vector<std::string> slotBrands(const CareerData& data, const assets::CarDef& def, int slot) {
    std::vector<std::string> out;
    if (slot < 0 || slot >= assets::kVisualSlots) return out;
    const std::string name = assets::kVisualSlotNames[slot];
    if (def.standardParts.count(name)) out.push_back("");
    const auto& drawn = drawnBrands(data);
    for (const assets::CarPart& p : def.customParts) {
        if (p.slot != name) continue;
        const auto it = drawn.find(&p);
        out.push_back(!p.brand.empty() ? p.brand : it != drawn.end() ? it->second : "AERO");
    }
    return out;
}

bool slotOffered(const assets::CarDef& def, int slot) {
    const assets::PartList list = assets::partList(def, slot);
    return !(list.meshes.empty() || (list.meshes.size() == 1 && list.firstIsStandard));
}

bool anyPerformancePart(const CarRecord& car) {
    for (int k = 0; k < 9; ++k) {
        if (car.parts[size_t(k)] > -1) return true;
    }
    return false;
}

std::vector<int> supplierParts(const CareerData& data, int category, const std::string& supplier, int level) {
    std::vector<int> out;
    const auto& list = data.parts->catalogue.of(assets::PartCategory(category));
    for (size_t i = 0; i < list.size(); ++i) {
        if (list[i].level == level && core::toLower(list[i].supplier) == core::toLower(supplier)) out.push_back(int(i));
    }
    return out;
}

void payStyling(Career& career, CarRecord& car, int price) {
    career.addMoney(-price);
    car.invested += float(price);
    career.state().player.carSpending = int(float(career.state().player.carSpending) + float(price));
    career.garageChanged();
}

} // namespace game::career
