#pragma once

// What the viewer settles before it opens a window: the install folder, the
// mods, the arcade race (and a replay's), the weather preset and the cars.

#include "assets/frontend/arcade_races.h"
#include "game/race/replay.h"
#include "game/race/weather.h"
#include "options.h"

#include <optional>
#include <string>
#include <vector>

namespace viewer {

// The install: --game DIR, saved to the user's settings folder
// (game-folder.txt) so later runs can leave it out. Throws when there is
// none, or it has no Juiced in it.
std::string resolveGameFolder(const std::string& given);

// The port's files next to the executable (`argv0`), and the enabled mods
// above the game (docs/port/modding.md).
void setupLayers(const Options& o, const char* argv0);

// The arcade race a race or replay runs, with the options it decides: track,
// route, the player's car, time of day, wet. The replay sets `o.arcade`.
struct RaceSetup {
    assets::ArcadeRaces races;
    const assets::ArcadeRace* race = nullptr;
    std::optional<game::Replay> replay;
};
void setupRace(Options& o, RaceSetup& setup);

// The weather preset (config/weather.txt): --weather, else the game's Wet
// or Clear by `o.wet`. Sets `o.wet` to the preset's.
game::WeatherPreset chooseWeather(Options& o);

// Every car with a stock model: cars/<name>.dat with models\<name>_stock.boh,
// ignoring the *_ui archives (one archive, xrx8, has no model).
std::vector<std::string> listCars(const std::string& installDir);

} // namespace viewer
