#pragma once

// The player's options on disk: settings.toml in the port's settings folder
// (game::Options). The first time, the graphics start from the game's own
// reg.cf1 (%APPDATA%\THQ\Juiced) and the rest from its profile's
// settings.dat (when there is one profile), and the file is written.

#include "assets/frontend/profile_save.h"
#include "game/options/options.h"

#include <optional>
#include <string>
#include <vector>

namespace engstrom {

// `fresh`: set when there was no file and no profile to start from (the
// defaults were made and written; the language's then apply).
game::Options loadOptions(const std::string& settingsFolder, bool* fresh = nullptr);
// The original game's own language setting (JuicedConfig's `language`
// value), -1 when there is none (or not on Windows).
int gameLanguageSetting();

// Writes them; false (logged) when the file cannot be written.
bool saveOptions(const std::string& settingsFolder, const game::Options& options);

} // namespace engstrom
