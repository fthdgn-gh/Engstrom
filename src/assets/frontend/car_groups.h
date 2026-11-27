#pragma once

// ArcadeUnlock.txt (scripts.dat): the cars by group, `Level` starting a
// group and `Car <id>` adding one (docs/formats/game-modes.md, "Custom
// race"). Custom race's group screen offers them by position: GROUP G is
// the file's first group ... GROUP A the seventh, ALL CARS the eighth (the
// file's `; H` .. comments are one letter off the menu's captions).

#include <string>
#include <vector>

namespace assets {

using CarGroups = std::vector<std::vector<std::string>>;  // car ids, by group

// Throws core::ParseError on a Car before any Level or an unknown keyword.
CarGroups parseCarGroups(const std::string& text, const std::string& name);

} // namespace assets
