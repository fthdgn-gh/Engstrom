#pragma once

// Show Off's bonus-move zones, read from the route's node files (.dlh) with
// no graphics: the marker nodes named Move... (any case) with their
// CRUISE_MOVE, CRUISE_MESSAGE and CRUISE_CROWD keys, and the GROUP_CROWD
// markers under each (its shouting crowds). Docs: docs/formats/game-modes.md,
// "Show Off".

#include "game/race/race_session.h"
#include "game/race/race_track.h"

#include <string>
#include <vector>

namespace game {

// The zones of `location`'s route in the given weather and time (the node
// files a route loads depend on them, as the track's do).
std::vector<RaceSession::ShowOffArea> loadShowOffAreas(const std::string& installDir, const RouteLocation& location,
                                                       bool wet, bool night);

} // namespace game
