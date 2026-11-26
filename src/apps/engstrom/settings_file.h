#pragma once

// The player's options on disk: settings.toml in the port's settings folder
// (game::Options). The first time, the graphics start from the game's own
// reg.cf1 (%APPDATA%\THQ\Juiced), and the file is written.

#include "game/options/options.h"

#include <string>

namespace engstrom {

game::Options loadOptions(const std::string& settingsFolder);
// Writes them; false (logged) when the file cannot be written.
bool saveOptions(const std::string& settingsFolder, const game::Options& options);

} // namespace engstrom
