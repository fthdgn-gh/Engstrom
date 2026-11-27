#pragma once

// The game's lap records (SAVE\HS\USERDATA in the user's application data):
// an 8-byte header (meaning open), then one 40-byte entry per route, in the
// order of a route table built into the game, which the port reads from
// config/record-routes.toml. Format: docs/formats/race-hud.md, "Lap records".

#include <cstdint>
#include <string>
#include <vector>

namespace assets {

struct LapRecord {
    std::string holder;   // who set it, as UTF-8 (the game stores UTF-16); "-" when nobody has
    float time = 300.0f;  // seconds; 300 means none. A cruise route holds its Show Off top score (0: none)
    bool set() const { return time > 0.0f && time < 300.0f; }
};

// The records in file order. Throws core::ParseError on a file of the wrong size.
std::vector<LapRecord> parseHighScores(const std::vector<uint8_t>& data);

// config/record-routes.toml: <slot> = "<world>". Returns the worlds by slot
// (empty where a slot is not listed). Throws core::ParseError, naming
// `source`, on a malformed entry.
std::vector<std::string> parseRouteList(const std::string& text, const std::string& source = "record-routes.toml");
// The port's record-routes.toml and the mods' after it: each sets the slots
// it lists.
std::vector<std::string> readRouteList();
// The same for another list in that form (car-table.toml).
std::vector<std::string> readNumberedList(const std::string& configName);

} // namespace assets
