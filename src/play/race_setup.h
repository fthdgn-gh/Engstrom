#pragma once

// What an arcade race sets up: its track and route, the time of day, the
// weather preset (config/weather.toml) and the player's car
// (docs/formats/game-modes.md, "Arcade").

#include "assets/frontend/arcade_races.h"
#include "game/race/weather.h"
#include "play/track_session.h"

#include <string>

namespace play {

// The track's time-of-day name for a race's Time ("morn", "noon", "eve", "night").
std::string timeOfDay(const assets::ArcadeRace& race);

// A weather preset by name (any case), else the game's Clear or Wet by `wet`
// (config/weather.toml; without it the plain Clear / Wet).
game::WeatherPreset weatherPreset(const std::string& name, bool wet);

// The session settings of arcade race `race` (number `number`): track,
// route, time, weather, the player's car, driving. False (and a warning)
// when its route is not found.
bool arcadeRaceConfig(const std::string& installDir, const assets::ArcadeRace& race, int number,
                      TrackSession::Config& out);

} // namespace play
