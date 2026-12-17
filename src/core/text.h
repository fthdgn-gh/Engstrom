#pragma once

// Small text helpers shared by the readers of the game's text formats.

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace core {

// Removes leading and trailing spaces, tabs and line breaks.
std::string trim(const std::string& s);

// ASCII lower case (file names in the archives are case-insensitive).
std::string toLower(std::string s);

// ASCII upper case.
std::string toUpper(std::string s);

// Latin-1 text (the game's 8-bit files: the controls files' names) as UTF-8;
// `upper`: its letters in capitals, the accented ones too (ü Ü).
std::string latin1ToUtf8(const std::string& s, bool upper = false);

// A whole number with commas between thousands (25,000), as the game writes
// scores in its messages and results.
std::string withThousands(int value);

// Calls `onPair(key, value)` for every "key = value" line in `text`, with
// both sides trimmed. Lines without '=' are skipped. Used by .pmd materials
// and .boh light flares.
void forEachKeyValue(const std::string& text,
                     const std::function<void(const std::string&, const std::string&)>& onPair);

// UTF-16LE text (an optional byte order mark first) as UTF-8 lines, split at
// line feeds with carriage returns dropped. Used by UI captions and the
// string tables.
std::vector<std::string> utf16Lines(const std::vector<uint8_t>& data);

// UTF-8 text as its characters' codes (a stray byte as itself).
std::vector<uint32_t> utf8ToCodes(const std::string& s);

} // namespace core
