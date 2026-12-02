#pragma once

// The game's string tables (scripts.dat english.txt, french.txt, ...): one
// quoted string per line, UTF-16LE, looked up by line number (0-based), e.g.
// english.txt line 33 "LAP COMPLETE". Format: docs/formats/ui-windows.md.

#include <cstdint>
#include <string>
#include <vector>

namespace assets {

// The lines as UTF-8, quotes and trailing spaces removed (a line without
// quotes as written; one with an opening quote only, to its end).
std::vector<std::string> parseGameText(const std::vector<uint8_t>& data);

} // namespace assets
