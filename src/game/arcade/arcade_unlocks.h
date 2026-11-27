#pragma once

// Which cars and routes the arcade has unlocked (docs/formats/game-modes.md,
// "Custom race"): custom race offers only those. The game keeps them as
// their own flags, set as the arcade's progress moves on; the port derives
// them from the progress by the same rules:
//
// - a normal series open: the routes of its races 1-4, the Track routes of
//   its [UnlockTracks] block, and the player cars of its races 1-4;
// - its race 5 unlocked: race 5's route;
// - its race 5 won: the BonusTrack routes of its block;
// - any race completed: the car the player drove in it.
//
// (Open: a car the game also unlocks with race 5; not known which.)

#include "assets/frontend/arcade_races.h"
#include "game/arcade/arcade_progress.h"

#include <set>
#include <string>

namespace game {

class ArcadeUnlocks {
public:
    ArcadeUnlocks(const ArcadeProgress& progress, const assets::ArcadeRaces& races);

    bool carUnlocked(const std::string& car) const;      // a car id, any case
    bool routeUnlocked(const std::string& world) const;  // a route's world without .wld, any case

private:
    std::set<std::string> cars_, routes_;  // lower case
};

} // namespace game
