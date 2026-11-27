#pragma once

// The player's options on disk: settings.toml in the port's settings folder
// (game::Options). The first time, the graphics start from the game's own
// reg.cf1 (%APPDATA%\THQ\Juiced), and the file is written.

#include "game/options/options.h"

#include <string>

namespace engstrom {

// `fresh`: set when there was no file (the defaults were made and written).
game::Options loadOptions(const std::string& settingsFolder, bool* fresh = nullptr);
// The original game's own language setting (JuicedConfig's `language`
// value), -1 when there is none (or not on Windows).
int gameLanguageSetting();
// Writes them; false (logged) when the file cannot be written.
bool saveOptions(const std::string& settingsFolder, const game::Options& options);

} // namespace engstrom
