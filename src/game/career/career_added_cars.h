#pragma once

// The career's data for the cars added after the game's 53
// (docs/formats/saves.md, "Added cars"): CMSGlobal.sav has room for the
// game's cars only. Two places keep it:
//  - J1CustomCars.sav, the entry J1CustomCars (the original game's car
//    plugin) adds to juicey.dat: its custom_cars.ini cars by number, so a
//    profile moves between Engstrom and the game with the plugin;
//  - AddedCars in engstrom.dat: every added car by its id, and which cars
//    the save's car numbers meant, so the cars can change between sessions
//    (a mod switched off, another added).

#include "game/career/career_data.h"
#include "game/career/career_state.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace game::career {

inline constexpr const char* kToolCarsEntry = "J1CustomCars.sav";
inline constexpr const char* kAddedCarsSection = "AddedCars";
inline constexpr const char* kGearboxEntry = "J1CustomCarsGearbox.sav";

// What a profile keeps of its added cars, beside CMSGlobal.sav.
struct AddedCarsSave {
    std::optional<std::vector<uint8_t>> toolEntry;  // juicey.dat's J1CustomCars.sav
    std::optional<std::vector<uint8_t>> own;        // engstrom.dat's AddedCars
    std::optional<std::vector<uint8_t>> gearboxes;  // juicey.dat's J1CustomCarsGearbox.sav
};

// J1CustomCarsGearbox.sav: the garage cars with a gearbox variant fitted
// or bought (CarRecord::gearboxFitted / gearboxOwned), by garage place and
// record name.
std::vector<uint8_t> writeGearboxEntry(const CareerState& state);
// Its records onto the garage: one whose place holds another car is
// dropped. False when it does not check out (the cars keep their own
// gearboxes).
bool readGearboxEntry(CareerState& state, const std::vector<uint8_t>& entry);
// Whether any garage car has a variant fitted or bought.
bool hasGearboxVariants(const CareerState& state);

// J1CustomCars.sav for `player`'s custom_cars.ini cars (the plugin's 74
// places; those the install has no car for as in a new career). None when
// the install has no such cars (a profile's entry is then left as it is).
std::optional<std::vector<uint8_t>> writeToolCarsEntry(const PlayerState& player, const CareerData& data);
// Its places read into `player` (sized by fitCarTables). False when it is
// not an entry that checks out (magic, version, size, CRC-32): the cars
// keep a new career's values, as the plugin does.
bool readToolCarsEntry(PlayerState& player, const CareerData& data, const std::vector<uint8_t>& entry);

// AddedCars for `state`: each added car's id, its number now and its
// unlocks.
std::vector<uint8_t> writeAddedCars(const CareerState& state, const CareerData& data);
// Read into `state` (fitCarTables first): a car by its id; the dealer's
// cars and the events' models past the game's renumbered to this
// install's numbers (0 for a car it no longer has). False when the
// section cannot be read (a later version, or short).
bool readAddedCars(CareerState& state, const CareerData& data, const std::vector<uint8_t>& section);

// Both read into a loaded `state`: AddedCars when there is one, else the
// plugin's entry.
void applyAddedCars(CareerState& state, const CareerData& data, const AddedCarsSave& save);

} // namespace game::career
