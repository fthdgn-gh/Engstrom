#pragma once

// Where Elimination is offered (docs/port/elimination.md): Engstrom's own
// race type, in the custom race and the career only where a mod's
// config/elimination.toml says so. Without one: nowhere.

#include <string>

namespace game {

struct EliminationSettings {
    bool customRace = false;  // a race type of the custom race
    int career = 0;           // one in this many of the career's races that can be; 0 none
    bool hosting = false;     // a meet type of the career's HOST
};

// One file's keys over `to`. Throws core::ParseError on a wrong one.
void addEliminationSettings(EliminationSettings& to, const std::string& text, const std::string& source);
// Every mod's, later ones over earlier ones; a wrong file is reported and skipped.
EliminationSettings readEliminationSettings();

} // namespace game
