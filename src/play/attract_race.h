#pragma once

// The attract demo's race (docs/formats/replays.md, "The attract demo"):
// a replay file from the install's attracts folder, and the race it holds
// (its route, laps, time and weather, its cars dressed as recorded).

#include "assets/car/car_look.h"
#include "game/race/race_car.h"
#include "game/race/race_spec.h"
#include "game/race/replay_file.h"

#include <memory>
#include <string>
#include <vector>

namespace play {

struct AttractRace {
    game::ReplayFile file;
    game::RaceSpec spec;
    std::vector<game::RaceEntry> entries;  // no player: the file's cars, in its order
    std::vector<assets::CarLook> looks;
};

// `attracts\attract<number>` (1 or 2, as the game alternates them); null
// (logged) when it is missing or unreadable.
std::unique_ptr<AttractRace> loadAttractRace(const std::string& installDir, int number);

} // namespace play
