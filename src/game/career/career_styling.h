#pragma once

// The workshop's styling rules (docs/formats/career.md, "Styling"): what
// each look costs, what is unlocked, which brand each body-kit part shows.

#include "game/career/career.h"
#include "game/career/career_data.h"

#include <string>
#include <vector>

namespace game::career {

inline constexpr int kNoPart = 127;  // a visual slot left empty ("None")

// A body-kit entry's price: None $500, the fitted entry $0, STOCK (0)
// $500, entry j >= 1 $500 x (j + 4).
int bodyKitPrice(int entry, int fitted);
// Entry j of a slot whose unlock (the player's for the car) is `unlock`.
inline bool bodyKitUnlocked(int entry, int unlock) {
    return entry <= unlock + 1;
}
// A vinyl's price: None $0, PROTO $12,000, 1..14 $1,000, 15..22 $5,000,
// the rest $9,000.
int decalPrice(int entry);

// The brand each entry of a car's visual slot list shows ("" for its
// STANDARD entry). A CUSTOM line without one gets the game's load-time
// draw: rand() % 3, 2 NUUK, else AERO.
std::vector<std::string> slotBrands(const CareerData& data, const assets::CarDef& def, int slot);
// Whether STYLING lists the slot: not when the car has no choices there
// (an empty list, or only a real STANDARD part).
bool slotOffered(const assets::CarDef& def, int slot);
// A fitted body-kit value as the shops read it: a stock slot (-1) is 0
// once the car is built.
inline int fittedEntry(int value) {
    return value == -1 ? 0 : value;
}
// Any performance part fitted (suspension .. induction; the sponsor decals
// need one).
bool anyPerformancePart(const CarRecord& car);

// The parts of `category` from `supplier` at `level`, as part indices.
std::vector<int> supplierParts(const CareerData& data, int category, const std::string& supplier, int level);

// A styling purchase: the money, the car's investment, the car spending.
void payStyling(Career& career, CarRecord& car, int price);

} // namespace game::career
