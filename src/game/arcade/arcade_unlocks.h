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
#include "assets/frontend/profile_save.h"
#include "game/arcade/arcade_progress.h"

#include <set>
#include <string>
#include <vector>

namespace game {

class ArcadeUnlocks {
public:
    ArcadeUnlocks(const ArcadeProgress& progress, const assets::ArcadeRaces& races);
    // The same, and what the player's save has unlocked: its car locks by
    // the game's car table (`carTable`, config/car-table.toml), its location
    // locks by its route table (`routeTable`, config/record-routes.toml).
    ArcadeUnlocks(const ArcadeProgress& progress, const assets::ArcadeRaces& races, const assets::ArcadeSave& save,
                  const std::vector<std::string>& carTable, const std::vector<std::string>& routeTable);

    // The unlocked cars and routes into a save's locks (by the tables, as
    // the constructor reads them); what is unlocked stays unlocked.
    void store(assets::ArcadeSave& save, const std::vector<std::string>& carTable,
               const std::vector<std::string>& routeTable) const;

    // Every car and route open (the LAN game's set-up and car choice).
    static ArcadeUnlocks everything();

    bool carUnlocked(const std::string& car) const;      // a car id, any case
    bool routeUnlocked(const std::string& world) const;  // a route's world without .wld, any case

private:
    ArcadeUnlocks() = default;
    std::set<std::string> cars_, routes_;  // lower case
    bool all_ = false;
};

} // namespace game
