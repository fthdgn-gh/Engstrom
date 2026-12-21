#pragma once

// Reading the game's files wherever they are: the file system, or a tree of
// files served at a path of its own (Android's folder picked by the player,
// docs/port/android.md: its files are not reachable by path; a mod in its
// zip, core/zip_tree.h).
// Read only. Engstrom's own files (settings, saves, the log) are not read
// through here: they are always on the file system.

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace core::storage {

// A file open for reading at any offset. One thread at a time.
class File {
public:
    virtual ~File() = default;
    virtual uint64_t size() const = 0;
    // `size` bytes at `offset` into `out`; false if they cannot all be read.
    virtual bool readAt(uint64_t offset, void* out, size_t size) = 0;
};

enum class Kind { None, File, Folder };

// A tree of files served under a path (Tree::mount): paths below it are
// relative, '/' separated, exact case unless ignoresCase ("" is the tree's
// top).
class Tree {
public:
    virtual ~Tree() = default;
    virtual Kind kind(const std::string& relative) const = 0;
    virtual std::unique_ptr<File> open(const std::string& relative) const = 0;
    virtual std::vector<std::string> list(const std::string& relative) const = 0;  // names
    // It finds a name in any case itself.
    virtual bool ignoresCase() const { return false; }
};

// Serves `tree` at `root` (an absolute path no file system has a folder at,
// such as "/@picked"), replacing a tree there before. Any thread.
void mount(const std::string& root, std::shared_ptr<Tree> tree);

// Null when there is no such file or it cannot be opened.
std::unique_ptr<File> open(const std::string& path);
// The whole file; nothing when it cannot be read.
std::optional<std::vector<uint8_t>> readAll(const std::string& path);
Kind kind(const std::string& path);
inline bool isFile(const std::string& path) {
    return kind(path) == Kind::File;
}
inline bool isFolder(const std::string& path) {
    return kind(path) == Kind::Folder;
}
// The names in a folder (none if it is not one).
std::vector<std::string> list(const std::string& folder);
// `path` is in a mounted tree, not on the file system.
bool inTree(const std::string& path);
// Whether names at `path` are found in any case (a tree's ignoresCase, or
// the target's file system: Windows', the Vita's memory card; a Mac's volume
// may not): a name not found as it is asked for is then not there, and its
// folder need not be listed (slow on a console's card, and a movie is looked
// for under seven extensions).
bool ignoresCase(const std::string& path);

} // namespace core::storage
