#pragma once

// Folder operations that every target can do, where std::filesystem's own
// go wrong on the PS Vita: remove_all fails there ("Directory not empty":
// deleting while the folder is open for listing breaks the listing), its
// status calls misreport folders the game itself made (a mod's, 2026-12-20:
// a folder taken for missing, a check that failed), and absolute takes
// "ux0:data/..." for a relative path (POSIX paths have no device names) and
// puts the current folder in front of it. On the Vita these use the
// system's own calls (sceIo*); elsewhere std::filesystem's.

#include <filesystem>
#include <string>

namespace core {

// Removes `folder` and everything in it: each folder's names are read first,
// then removed. True when nothing of it is left (also when it was not there).
bool removeFolder(const std::filesystem::path& folder);

// Whether `path` is a folder (false when it is not there, or not one).
bool isFolder(const std::filesystem::path& path);

// Makes `folder` and every folder above it that is missing. False when one
// cannot be made; `why` then names it and the system's reason.
bool makeFolders(const std::filesystem::path& folder, std::string* why = nullptr);

// `path` made absolute against the current folder, normalised; a path that
// starts with a device ("ux0:", "app0:") is absolute already.
std::filesystem::path absolutePath(const std::filesystem::path& path);

} // namespace core
