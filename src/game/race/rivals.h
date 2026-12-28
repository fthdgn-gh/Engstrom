#pragma once

// How hard the player's rivals drive, where a mod's config/rivals.toml says
// so. Engstrom's own: with no file they drive as the game's do.
// docs/port/rivals.md.

#include <string>

namespace game {

// config/rivals.toml, a later mod's keys over an earlier one's.
struct RivalTuning {
    float skill = 0;     // -1..1, added to a rival's skill (which stays within 0..1)
    float catchUp = 1;   // 0..2 of the game's: the skill a rival gains behind the player
    float easeOff = 1;   // 0..2 of the game's: what it gives up far ahead of the player
    float mistakes = 1;  // 0..10 times as often as the game's
};
// Adds one file's keys. Throws core::ParseError naming the line.
void addRivalTuning(RivalTuning& tuning, const std::string& text, const std::string& source);
// Every mod's file; one that cannot be read is logged and left out.
RivalTuning readRivalTuning();

} // namespace game
