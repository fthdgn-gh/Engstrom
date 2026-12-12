#pragma once

// The career's rules about cars (docs/formats/career.md, "Car values",
// "Unlocks", "A new career"): what a car record is worth, sells for and
// costs to repair; a new record and the part randomiser on it; the per-car
// unlocks.

#include "core/crt_random.h"
#include "game/career/career_data.h"
#include "game/career/career_state.h"
#include "game/race/fitted_parts.h"

#include <array>
#include <vector>

namespace game::career {

// Value, capped value (each added term at most 15000), sell value.
int carValue(const CarRecord& car, const CareerData& data);
int cappedCarValue(const CarRecord& car, const CareerData& data);
int sellValue(const CarRecord& car, const CareerData& data, float repairCost);
// `bodyDamage`: the record's body damage 0..1 (bodyDamage below).
float repairCost(const CarRecord& car, const CareerData& data, float bodyDamage);
// The record's body damage 0..1: the mean of its damaged cells' damage x
// 0.05 (docs/formats/career.md, "Car values").
float bodyDamage(const CarRecord& car);
// The full repair (the free repair's, the garage's): body, wear, nitro tank,
// the steering, neon and nitro-leak failures (not a blown turbo).
void repairCar(CarRecord& car);

// A car that must be repaired before it races (and whose workshop menu
// offers REPAIR / MAINTAIN): body damage, tyres or brakes worn past 0.1, or
// a fitted nitro's tank not full.
bool needsRepair(const CarRecord& car);

// What a race left on a car: each damage cell's dent (the grid's order) and
// the failures latched.
struct RaceDamage {
    std::array<float, 256> cells{};
    bool steering = false, turbo = false, leak = false;
    bool neonDamaged = false, neonGone = false;  // the neon flickered / was destroyed
};
// Kept with the car after a career race: each cell's damage up to its cap of
// 20 (as the save keeps it, x 12.75 truncated), the failures latched.
void addRaceDamage(CarRecord& car, const RaceDamage& damage);
// Kept with the car after a career race or a test drive: its tyre and brake
// wear, and (with a nitro fitted) what is left in its tank, 0..15. Nothing
// when `nitroTank` is below 0 (not known).
void keepRaceWear(CarRecord& car, float tyreWear, float brakeWear, float nitroTank);
// The damage a Poor car from the dealer arrives with, its pattern 1..3
// (docs/formats/career.md, "The car dealer"): 25 hits drawn from `random`
// (front, one side, rear), each adding to the cell its point bins to.
RaceDamage poorCarDamage(int pattern, core::CrtRandom& random);

// What the record has fitted, for building the car: its parts, nitro tank,
// gear slider, chip and horn; its wear and tyre and brake wear too when
// `wear` (the player's crew's cars race on their own records; a rival's
// copy starts unworn: docs/formats/car-dynamics.md, "Wear").
FittedParts recordParts(const CarRecord& car, bool wear);
// A stock record of car table entry `car`: the record's defaults.
CarRecord newCarRecord(const CareerData& data, int car);
// The record's car table index (0 when its name is not a car's).
int recordCar(const CarRecord& car, const CareerData& data);
// The game's part randomiser on a record: a random body kit, neon, tint and
// ride height, performance parts (best: the Prototype ones; else of `level`
// 0..3, any with -1), neon and decal colours, a full nitro tank.
void randomiseRecord(CarRecord& car, const CareerData& data, bool best, int level, core::CrtRandom& random);
// Its power (CarRecord::bhp) from its parts.
void computePower(CarRecord& car, const CareerData& data);
// Fitted parts of Prototype level (the prototype events' test counts them).
int prototypeParts(const std::array<int8_t, kSlots>& parts, const CareerData& data);

// `car` in crew `crew`'s look (docs/formats/career.md, "A rival crew's
// look"): its paint, rim, neon, rim colour and vinyl (PROTO on a prototype).
void applyCrewLook(CarRecord& car, int crew, const CareerData& data);

// A row of the workshop's list of the garage (docs/formats/career.md, "The
// workshop"): the garage index, the car, damaged (any body damage), a
// prototype (4 or more prototype-level parts), power, sell value and drive.
// Sorted by power, highest first, then the damaged ones first (each pass
// keeps the order of equals).
struct GarageRow {
    int index = 0, car = 0;
    bool damaged = false, prototype = false;
    int bhp = 0, sellValue = 0, drive = 0;
};
std::vector<GarageRow> garageRows(const std::vector<CarRecord>& garage, const CareerData& data);

// Gives car table entry `car` up to `count` unlocks from its place in the
// unlock table. False when the table ran out first.
bool giveUnlocks(PlayerState& player, int car, int count, const CareerData& data);
// J1CustomCars: a car's gearbox variant `n` (1..3) is for sale once the
// model's highest performance unlock (the categories the career opens)
// reaches n - 1 (Street for the first, Sports, Competition).
bool gearboxUnlocked(const PlayerState& player, int car, int n);

// The player's per-car tables sized to `data`'s cars; a car new to them
// starts as in a new career (nothing, then its first 9 unlock steps).
void fitCarTables(PlayerState& player, const CareerData& data);

// A car won on a pink slip ("Pink slips"): its car table entry's unlocks
// raised to what it has fitted. Each performance category to its part's
// level (the category's first part when the slot is past the list), each
// visual slot to the fitted index (slot 3: 100, every one).
void unlockFitted(PlayerState& player, const CarRecord& car, const CareerData& data);
// The performance categories alone (an online pink slip's win).
void unlockFittedParts(PlayerState& player, const CarRecord& car, const CareerData& data);

} // namespace game::career
