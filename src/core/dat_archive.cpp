#include "core/dat_archive.h"

#include "core/byte_reader.h"
#include "core/sections.h"
#include "core/text.h"

#include <cstdint>
#include <zlib.h>

#include <stdexcept>

namespace core {

namespace {

// The game's form: lower case, backslash separators.
std::string normalisePath(const std::string& path) {
    std::string s = toLower(path);
    for (char& c : s) {
        if (c == '/') c = '\\';
    }
    return s;
}

std::vector<uint8_t> readAt(std::ifstream& file, uint64_t offset, size_t size, const std::string& path) {
    std::vector<uint8_t> out(size);
    file.clear();
    file.seekg(std::streamoff(offset));
    if (!file.read(reinterpret_cast<char*>(out.data()), std::streamsize(size))) {
        throw ParseError(path + ": cannot read " + std::to_string(size) + " bytes at offset " + std::to_string(offset));
    }
    return out;
}

} // namespace

uint32_t datNameHash(const std::string& path) {
    // Every pair (i <= j) of characters contributes; arithmetic wraps at
    // 32 bits like the original. A one-character name hashes to 0.
    const std::string s = normalisePath(path);
    const size_t n = s.size();
    uint32_t hash = 0;
    if (n > 1) {
        for (size_t i = 0; i + 1 < n; ++i) {
            const uint32_t ci = uint8_t(s[i]);
            for (size_t j = i; j < n; ++j) {
                const uint32_t cj = uint8_t(s[j]);
                hash += (ci + uint32_t(i)) * (ci + 7) * (cj + 19) * (cj + uint32_t(j));
            }
        }
    }
    return hash % 0xEE6B2800u;
}

std::ifstream DatArchive::open() const {
    std::ifstream file(path_, std::ios::binary);
    if (!file) throw std::runtime_error(path_ + ": cannot open");
    return file;
}

DatArchive::DatArchive(const std::string& path) : path_(path) {
    static Section& opening = section("files: archives opened");
    const SectionTimer timer(opening);
    std::ifstream file = open();
    file.seekg(0, std::ios::end);
    const uint64_t fileSize = uint64_t(file.tellg());
    fileSize_ = fileSize;

    const std::vector<uint8_t> header = readAt(file, 0, 8, path);
    ByteReader h(header, path);
    const int32_t count = h.i32();
    const uint32_t tableOffset = h.u32();
    if (count < 0 || tableOffset + uint64_t(count) * 20 > fileSize) {
        throw ParseError(path + ": not a Juiced .dat archive");
    }

    const std::vector<uint8_t> table = readAt(file, tableOffset, size_t(count) * 20, path);
    ByteReader t(table, path);
    entries_.reserve(size_t(count));
    for (int32_t i = 0; i < count; ++i) {
        const uint32_t hash = t.u32();
        Entry e;
        e.offset = t.u32();
        e.chunkCount = t.i32();
        e.packedSize = t.i32();
        e.size = t.i32();
        entries_.emplace(hash, e);
    }
}

bool DatArchive::contains(const std::string& name) const {
    return entries_.count(datNameHash(name)) != 0;
}

std::optional<std::vector<uint8_t>> DatArchive::read(const std::string& name) {
    static Section& reading = section("files: archive reads");
    const SectionTimer timer(reading);
    auto it = entries_.find(datNameHash(name));
    if (it == entries_.end()) {
        return std::nullopt;
    }
    return readEntry(it->second);
}

ArchiveContents DatArchive::readAll() {
    static Section& reading = section("files: archive reads");
    const SectionTimer timer(reading);
    ArchiveContents contents;
    for (const auto& [hash, entry] : entries_) contents[hash] = readEntry(entry);
    return contents;
}

std::vector<uint8_t> DatArchive::readEntry(const Entry& entry) {
    // Every size is checked before it is used: a bad one (a damaged file,
    // or memory overwritten since the table was read) is named here instead
    // of asking for an impossible allocation later.
    const auto corrupt = [&](const std::string& what) {
        return ParseError(path_ + ": corrupt entry at offset " + std::to_string(entry.offset) + " (size " +
                          std::to_string(entry.size) + ", " + std::to_string(entry.chunkCount) + " chunks): " + what);
    };
    if (entry.size < 0 || entry.chunkCount < 0) throw corrupt("negative");
    std::ifstream file = open();
    if (entry.packedSize == 0) {
        if (entry.offset + uint64_t(entry.size) > fileSize_) throw corrupt("past the file's end");
        return readAt(file, entry.offset, size_t(entry.size), path_);
    }
    if (entry.offset + uint64_t(entry.chunkCount) * 8 > fileSize_) throw corrupt("chunk table past the file's end");
    if (uint64_t(entry.size) > uint64_t(entry.chunkCount) * 0x8000) throw corrupt("larger than its chunks inflate to");

    // Compressed: a list of (offset, size) chunks, each a zlib stream of at
    // most 0x8000 bytes when inflated.
    const std::vector<uint8_t> chunkTable = readAt(file, entry.offset, size_t(entry.chunkCount) * 8, path_);
    ByteReader chunks(chunkTable, path_);
    std::vector<uint8_t> out(size_t(entry.size));
    size_t written = 0;
    for (int32_t i = 0; i < entry.chunkCount; ++i) {
        const uint32_t chunkOffset = chunks.u32();
        const int32_t chunkSize = chunks.i32();
        if (chunkSize <= 0 || chunkOffset + uint64_t(chunkSize) > fileSize_) {
            throw corrupt("chunk " + std::to_string(i) + " at " + std::to_string(chunkOffset) + ", " +
                          std::to_string(chunkSize) + " bytes");
        }
        const std::vector<uint8_t> packed = readAt(file, chunkOffset, size_t(chunkSize), path_);
        uLongf outLength = uLongf(out.size() - written);
        if (uncompress(out.data() + written, &outLength, packed.data(), uLong(packed.size())) != Z_OK) {
            throw ParseError(path_ + ": cannot inflate chunk at offset " + std::to_string(chunkOffset));
        }
        written += outLength;
    }
    if (written != out.size()) {
        throw ParseError(path_ + ": entry inflated to " + std::to_string(written) + " bytes, expected " +
                         std::to_string(out.size()));
    }
    return out;
}

} // namespace core
