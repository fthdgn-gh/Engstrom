#pragma once

// Where the player's Juiced is installed: given once (--game DIR), then
// remembered in the user's settings folder (game-folder.txt); else found:
// Engstrom's own folder, then the game's registry hints (Windows).
// docs/port/building.md, "Running".

#include <string>

namespace play {

// The install folder: `given` (remembered; it must hold the game), else
// the first that holds Juiced (scripts.dat) of: the remembered one,
// `executableFolder`, the registry's apppath, the uninstall entry's
// InstallLocation. Throws when none does.
std::string resolveGameFolder(const std::string& given, const std::string& executableFolder = {});

} // namespace play
