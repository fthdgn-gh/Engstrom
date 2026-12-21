#pragma once

// Zip files: a downloaded mod unpacked into the mods folder, or read where
// it is (core/zip_tree.h; docs/port/modding.md, "Getting mods"). Read as a
// stream, a piece at a time, so a small target never holds a whole zip or
// file in memory. Only what a mod needs: stored and deflated entries, no
// Zip64, no encryption.
//
// Every name is checked before anything is read or written: it must be a
// plain relative path of printable ASCII (no '\', ':', '..', drive, device
// name or link), and no two may be the same with case ignored, so nothing
// lands outside the folder on any target.

#include <cstdint>
#include <fstream>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace core {

struct ZipLimits {
    uint64_t maxBytes = 1024ull * 1024 * 1024;  // unpacked, all files together
    uint32_t maxEntries = 50000;
    uint32_t maxRatio = 1000;  // unpacked size over packed, per file (a zip bomb)
};

// Whether `name` (an entry's, '/' between folders, a folder's ending in
// '/') is safe to unpack as a relative path.
bool safeZipName(const std::string& name);

struct ZipEntry {
    std::string name;  // '/' between folders, a folder's ending in '/'
    uint16_t method = 0, flags = 0, madeBy = 0;
    uint32_t crc = 0, packed = 0, size = 0, external = 0, offset = 0;
    bool folder() const { return !name.empty() && name.back() == '/'; }
};

// The entries of the zip at `zipPath`, every name, size and kind checked
// against `limits` and each other. `zipSize`: the zip file's own. False with
// the reason in `error`.
bool readZipList(const std::string& zipPath, const ZipLimits& limits, std::vector<ZipEntry>& out, std::string* error,
                 uint64_t* zipSize = nullptr);

// One entry's bytes, unpacked as they are read, in order. Its size and CRC
// are checked as its last byte is read. Holds the zip open.
class ZipEntryReader {
public:
    ZipEntryReader(const std::string& zipPath, ZipEntry entry);
    ~ZipEntryReader();
    ZipEntryReader(const ZipEntryReader&) = delete;
    ZipEntryReader& operator=(const ZipEntryReader&) = delete;

    const ZipEntry& entry() const { return entry_; }
    uint64_t zipSize() const { return zipSize_; }
    // To the entry's start, checking its header: before the first read.
    bool start(std::string* error);
    uint64_t position() const { return position_; }
    // The next `n` bytes (no more than are left).
    bool read(void* out, size_t n, std::string* error);
    // On to `position`: a stored entry is not read up to there (its CRC then
    // goes unchecked), a deflated one is, from its start when it is behind.
    bool seek(uint64_t position, std::string* error);

private:
    struct Inflater;
    bool readZip(uint64_t at, void* out, size_t n);
    bool unpack(uint8_t* out, size_t n, size_t& got, std::string* error);
    bool finish(std::string* error);

    std::ifstream in_;
    ZipEntry entry_;
    uint64_t zipSize_ = 0;
    uint64_t data_ = 0;      // where the entry's packed bytes start
    uint64_t taken_ = 0;     // packed bytes read
    uint64_t position_ = 0;  // unpacked bytes given
    uint32_t crc_ = 0;
    bool whole_ = true;  // every byte up to position_ is in crc_
    bool finished_ = false;
    std::unique_ptr<Inflater> inflater_;  // (a deflated entry)
};

// Unpacks the zip at `zipPath` into the folder `dest`, which must not exist
// (it is made; on failure it is removed again). `progress` (bytes written,
// bytes in all) may stop it by returning false. False with the reason in
// `error`.
bool unpackZip(const std::string& zipPath, const std::string& dest, const ZipLimits& limits, std::string* error,
               const std::function<bool(uint64_t, uint64_t)>& progress = {});

// Writes a zip of `files` (name, bytes), deflated: tests' and tools' zips.
bool writeZip(const std::string& zipPath, const std::vector<std::pair<std::string, std::vector<uint8_t>>>& files);

} // namespace core
