#pragma once

// Reader for Juiced .dat archives. Format: docs/formats/dat-archive.md

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace core {

namespace storage {
class File;
}

// Hash used to key archive entries: computed over the lower-case path with
// backslash separators, e.g. "mesh\\mats\\black2.pmd".
uint32_t datNameHash(const std::string& path);

// An archive's every entry, uncompressed, by its name's hash
// (DatArchive::readAll).
using ArchiveContents = std::unordered_map<uint32_t, std::vector<uint8_t>>;

class DatArchive {
public:
    // Opens the archive and reads its entry table. Throws ParseError or
    // std::runtime_error when the file is missing or malformed.
    explicit DatArchive(const std::string& path);

    const std::string& path() const { return path_; }
    size_t entryCount() const { return entries_.size(); }

    bool contains(const std::string& name) const;

    // The entry's uncompressed bytes, or nothing if the archive has no such
    // name. `name` uses the game's form ("textures\\black2.ddt"); case and
    // forward slashes do not matter.
    std::optional<std::vector<uint8_t>> read(const std::string& name);

    // Every entry, uncompressed: for a load that reads most of an archive,
    // done on another thread beforehand (GameFiles::readAhead).
    ArchiveContents readAll();

private:
    struct Entry {
        uint32_t offset;
        int32_t chunkCount;
        int32_t packedSize;
        int32_t size;
    };

    std::vector<uint8_t> readEntry(const Entry& entry);
    std::unique_ptr<storage::File> open() const;

    // The file is open only while it is read: a game keeps dozens of
    // archives mounted (the track's, every car's), more than the PS Vita lets
    // a program have open at once.
    std::string path_;
    uint64_t fileSize_ = 0;  // every offset and size read is checked against it
    std::unordered_map<uint32_t, Entry> entries_;
};

} // namespace core
