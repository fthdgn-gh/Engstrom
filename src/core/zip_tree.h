#pragma once

// A mod read from its zip where it is, without unpacking it: for the PS
// Vita, whose folders go only 10 levels deep (docs/port/modding.md, "The PS
// Vita"). The files of the zip are a tree core::storage serves at a path
// beside it (core::scanMods), so everything reading a mod's folder reads
// them.
//
// The zip's list is read once, when the tree is made; asking what is there
// reads nothing. Each file opened opens the zip for itself (any thread) and
// closes it again, so a zip no file of which is being read can be moved,
// replaced or deleted. A tree whose zip changed under it opens nothing.

#include "core/storage.h"

#include <memory>
#include <string>

namespace core {

// A folder with no mod.toml that holds this file is the mod in it.
constexpr const char* kZippedMod = "mod.zip";

// The mod in the zip at `zipPath`: the zip's top, or its one folder when
// the mod.toml is in that. Names in any case, as on the Vita's own file
// system. Null with the reason in `error` when it cannot be read, a name in
// it is unsafe (core/zip.h) or it holds no mod.toml there.
std::shared_ptr<storage::Tree> openZippedMod(const std::string& zipPath, std::string* error);

} // namespace core
