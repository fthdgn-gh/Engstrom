#pragma once

// The port's own config files (config/*.toml, and the same files in mods):
// TOML (https://toml.io), read with toml++. The game's own data files keep
// their formats; these are the tables the game keeps in its executable.
// docs/port/modding.md, "Config files".

#include <toml++/toml.hpp>

#include <string>
#include <vector>

namespace core {

// Parses a config file. Throws core::ParseError "<source> line <n>: <why>".
toml::table parseConfig(const std::string& text, const std::string& source);

// Throws core::ParseError at `node`'s line in `source`.
[[noreturn]] void configError(const toml::node& node, const std::string& source, const std::string& why);

// A value as text: a string as it is, a number or true / false written out.
// Empty for a table or an array.
std::string configText(const toml::node& node);

// An array's values as text (configText), or a single value as a list of one.
std::vector<std::string> configList(const toml::node& node);

} // namespace core
