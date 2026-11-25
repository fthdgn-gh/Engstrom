#pragma once

// Where the player's Juiced is installed: given once (--game DIR), then
// remembered in the user's settings folder (game-folder.txt).

#include <string>

namespace play {

// The install folder: `given`, else the remembered one. Remembers a given
// folder. Throws when there is none, or it has no Juiced in it.
std::string resolveGameFolder(const std::string& given);

} // namespace play
