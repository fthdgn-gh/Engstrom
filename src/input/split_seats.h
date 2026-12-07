#pragma once

// Split screen's devices (docs/formats/split-screen.md, "Setup"; the port's
// rule, as the game's own is open): two players need two devices, the
// keyboard and a pad or two pads. Player 1 keeps the keyboard, the wheels
// and the first pad; player 2 claims a pad with START: any pad but the
// first when there are two or more, the only one when there is one (player
// 1 then has the keyboard and the wheels). A controller the system can
// split (the Switch's Joy-Con pair) offers it too: choosing it arranges them
// first (platform::Window::arrangeControllers).

#include "input/actions.h"
#include "platform/platform.h"

#include <utility>

namespace input {

// SPLITSCREEN can be chosen.
bool splitScreenPossible(const platform::Devices& devices);
// The pad whose START is down and that player 2 may claim; -1: none.
int splitClaim(const platform::Devices& devices);
// The players' seats once player 2 has pad `pad`.
std::pair<Seat, Seat> splitSeats(const platform::Devices& devices, int pad);

} // namespace input
