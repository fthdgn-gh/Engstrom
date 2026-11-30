#pragma once

// The workshop's TUNING SHOP (docs/formats/career.md, "The tuning shop"):
// upgrade packs, one per power class, built afresh at every visit from the
// car's unlocks and fitted parts with randomly chosen makers; and buying
// one.

#include "core/crt_random.h"
#include "game/career/career_data.h"
#include "game/career/career_state.h"

#include <array>
#include <vector>

namespace game::career {

struct TuningPack {
    int classNumber = 8;  // 1..8 ("UPGRADE CLASS n")
    float bhp = 0, price = 0;
    float topSpeed = 0, acceleration = 0, braking = 0, handling = 0;           // the meters, 0..1
    std::array<int8_t, kSlots> parts{-1, -1, -1, -1, -1, -1, -1, -1, -1, -1};  // by category, -1 not in it
};

// A performance part's level (0 Street .. 3 Prototype), -1 for stock.
int partLevel(const CareerData& data, int category, int slot);
// The maker's part of `category` and `level` the shops sell: a maker drawn
// at random (rand() % the makers of that level, in file order), its first
// part of the level. -1 when there is none.
int pickPart(const CareerData& data, int category, int level, core::CrtRandom& random);

// The packs on offer for `car` (weakest class first).
std::vector<TuningPack> tuningPacks(const CarRecord& car, const CareerData& data, const PlayerState& player,
                                    core::CrtRandom& random);
// A pack fitted: its parts on the car, the power again, the nitro tank full,
// no wear, the latched failures cleared; the price counted as spent on the
// car (the money is the caller's: Career::addMoney).
void fitPack(CarRecord& car, PlayerState& player, const TuningPack& pack, const CareerData& data);

// A part bought in the workshop's CUSTOMIZE: in its slot (a nitro fills
// the tank, tyres and brakes are new: no wear), the power again.
void fitPart(CarRecord& car, int category, int part, const CareerData& data);
// A part taken off (STOCK): the slot empty, no refund; the suspension also
// takes the ride height back to 0.
void removePart(CarRecord& car, int category, const CareerData& data);
// The makers of `category` at `level` (file order) and a maker's first part
// of that level, -1 none.
std::vector<std::string> partMakers(const CareerData& data, int category, int level);
int makersPart(const CareerData& data, int category, int level, const std::string& maker);

} // namespace game::career
