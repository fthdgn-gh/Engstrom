#pragma once

// Folder operations that every target can do. std::filesystem::remove_all
// fails on the PS Vita ("Directory not empty": deleting while the folder is
// open for listing breaks the listing), so Engstrom removes folders here.

#include <filesystem>

namespace core {

// Removes `folder` and everything in it: each folder's names are read first,
// then removed. True when nothing of it is left (also when it was not there).
bool removeFolder(const std::filesystem::path& folder);

} // namespace core
