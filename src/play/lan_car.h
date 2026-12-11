#pragma once

// A player's car as the LAN game sends it (the 0x74-byte car block,
// docs/formats/network.md): the career's car record without its wear,
// damage, money and counts. Built from a record, and back into one for the
// receiver, whose dress and parts then come as a career car's do
// (game::career::recordLook, recordParts). The car is built new, undamaged.

#include "assets/car/car_look.h"
#include "game/career/career_state.h"
#include "game/race/race_car.h"
#include "net/lan/session_messages.h"

namespace play {

net::lan::CarBlock carBlockOf(const game::career::CarRecord& car);
game::career::CarRecord carRecordOf(const net::lan::CarBlock& block);

// A car as a race would make it (its entry's parts, its dress), flattened
// into a record: how this machine's car is sent.
game::career::CarRecord carRecordOf(const game::RaceEntry& entry, const assets::CarLook& look);

// A block's car for the race: its entry (the car, its parts and horn, the
// player's name on its tag) and its dress. Every machine's car, this one's
// too, is made so: what this machine drives is what the others see.
struct LanCar {
    game::RaceEntry entry;
    assets::CarLook look;
};
LanCar lanCar(const net::lan::CarBlock& block, const std::string& name, const assets::PartCatalogue& catalogue);

} // namespace play
