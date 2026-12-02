#pragma once

// Where the player's Juiced is installed: given once (--game DIR), then
// remembered in the user's settings folder (game-folder.txt); else found:
// Engstrom's own folder, then the game's registry hints (Windows).
// docs/port/building.md, "Running".

#include <string>

namespace play {

// The install folder: `given` (remembered; it must hold the game), else
// the first that holds Juiced (scripts.dat) of: the remembered one,
// `executableFolder`, the system's places, the registry's apppath, the
// uninstall entry's InstallLocation. Throws a ProblemError (play/problem.h)
// naming every place looked at when none does, or when the one found lacks
// files Engstrom reads. `searchNothing` (testing): as if none held it.
std::string resolveGameFolder(const std::string& given, const std::string& executableFolder = {},
                              bool searchNothing = false);

} // namespace play
