#pragma once

// Engstrom's own version (CMakeLists.txt's project version), and comparing
// versions: what a mod's `engstrom` (the oldest Engstrom it runs on) is
// checked against (docs/port/modding.md, "Mods on disk").

#include <string>

namespace core {

// "0.2.1": this build's.
const std::string& engstromVersion();

// Dotted numbers compared number by number, a missing one 0 ("0.2" =
// "0.2.0"; "0.10" > "0.9"); a part that is not a number counts as 0.
// Negative, zero or positive as a is older than, the same as, or newer
// than b.
int compareVersions(const std::string& a, const std::string& b);

} // namespace core
