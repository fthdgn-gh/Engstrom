#pragma once

// A player's car as the LAN game sends it (the 0x74-byte car block,
// docs/formats/network.md): the career's car record without its wear,
// damage, money and counts. Built from a record, and back into one for the
// receiver, whose dress and parts then come as a career car's do
// (game::career::recordLook, recordParts). The car is built new, undamaged.

#include "game/career/career_state.h"
#include "net/lan/session_messages.h"

namespace play {

net::lan::CarBlock carBlockOf(const game::career::CarRecord& car);
game::career::CarRecord carRecordOf(const net::lan::CarBlock& block);

} // namespace play
