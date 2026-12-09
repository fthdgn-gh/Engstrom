#pragma once

// Zip files: a downloaded mod unpacked into the mods folder
// (docs/port/modding.md, "Getting mods"). Read as a stream, a piece at a
// time, so a small target never holds a whole zip or file in memory. Only
// what a mod needs: stored and deflated entries, no Zip64, no encryption.
//
// Unpacking checks every name before writing anything: a name must be a
// plain relative path of printable ASCII (no '\', ':', '..', drive, device
// name or link), and no two may be the same with case ignored, so nothing
// lands outside the folder on any target.

#include <cstdint>
#include <functional>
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

// Unpacks the zip at `zipPath` into the folder `dest`, which must not exist
// (it is made; on failure it is removed again). `progress` (bytes written,
// bytes in all) may stop it by returning false. False with the reason in
// `error`.
bool unpackZip(const std::string& zipPath, const std::string& dest, const ZipLimits& limits, std::string* error,
               const std::function<bool(uint64_t, uint64_t)>& progress = {});

// Writes a zip of `files` (name, bytes), deflated: tests' and tools' zips.
bool writeZip(const std::string& zipPath, const std::vector<std::pair<std::string, std::vector<uint8_t>>>& files);

} // namespace core
