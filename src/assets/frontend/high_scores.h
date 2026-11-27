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

// A records file with none set, as the game's table starts: every entry
// "-", 300 s (a cruise route: a top score of 0), car 0; the header 0.
// `routes`: the route table (readRouteList), a cruise route by its name.
std::vector<uint8_t> emptyHighScores(const std::vector<std::string>& routes);
// Whether `score` is a new record over `stored` (the game's test): on a
// cruise route a Show Off score strictly above it; else a lap strictly
// below it and of at least 1 s.
bool beatsRecord(bool cruise, float score, float stored);
// Sets entry `slot` of a records file: the holder (at most 15 characters,
// stored as UTF-16), the time or score, and the holder's car (its place in
// the game's car table, config/car-table.toml). False if `slot` is out of it.
bool putHighScore(std::vector<uint8_t>& file, size_t slot, const std::string& holder, float score, int car);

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
