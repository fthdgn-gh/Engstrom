#pragma once

// Folder operations that every target can do, where std::filesystem's own
// go wrong on the PS Vita: remove_all fails there ("Directory not empty":
// deleting while the folder is open for listing breaks the listing), and
// absolute takes "ux0:data/..." for a relative path (POSIX paths have no
// device names) and puts the current folder in front of it.

#include <filesystem>

namespace core {

// Removes `folder` and everything in it: each folder's names are read first,
// then removed. True when nothing of it is left (also when it was not there).
bool removeFolder(const std::filesystem::path& folder);

// `path` made absolute against the current folder, normalised; a path that
// starts with a device ("ux0:", "app0:") is absolute already.
std::filesystem::path absolutePath(const std::filesystem::path& path);

} // namespace core
