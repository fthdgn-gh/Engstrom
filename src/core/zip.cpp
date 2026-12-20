#include "core/zip.h"

#include "core/folders.h"
#include "core/text.h"

#include <zlib.h>
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>

namespace fs = std::filesystem;

namespace core {

namespace {

constexpr uint32_t kLocalHeader = 0x04034b50;
constexpr uint32_t kCentralHeader = 0x02014b50;
constexpr uint32_t kEnd = 0x06054b50;
constexpr size_t kChunk = 64 * 1024;

uint16_t get16(const uint8_t* p) {
    return uint16_t(p[0] | (p[1] << 8));
}
uint32_t get32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
void put16(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(uint8_t(v));
    out.push_back(uint8_t(v >> 8));
}
void put32(std::vector<uint8_t>& out, uint32_t v) {
    put16(out, v & 0xffff);
    put16(out, v >> 16);
}

struct Entry {
    std::string name;
    uint16_t method = 0, flags = 0, madeBy = 0;
    uint32_t crc = 0, packed = 0, size = 0, external = 0, offset = 0;
    bool folder() const { return !name.empty() && name.back() == '/'; }
};

// A file read in pieces at given places.
class Input {
public:
    explicit Input(const std::string& path) : in_(fs::path(path), std::ios::binary) {
        if (in_) {
            in_.seekg(0, std::ios::end);
            size_ = uint64_t(in_.tellg());
        }
    }
    bool ok() const { return bool(in_); }
    uint64_t size() const { return size_; }
    bool read(uint64_t at, void* out, size_t n) {
        if (at + n > size_) return false;
        in_.clear();
        in_.seekg(std::streamoff(at));
        in_.read(static_cast<char*>(out), std::streamsize(n));
        return size_t(in_.gcount()) == n;
    }

private:
    std::ifstream in_;
    uint64_t size_ = 0;
};

bool fail(std::string* error, const std::string& why) {
    if (error) *error = why;
    return false;
}

bool readDirectory(Input& in, std::vector<Entry>& out, uint32_t maxEntries, std::string* error) {
    // The end record: the last 22 bytes, or further back past a comment.
    const uint64_t back = std::min<uint64_t>(in.size(), 22 + 65535);
    std::vector<uint8_t> tail(size_t(back), 0);
    if (back < 22 || !in.read(in.size() - back, tail.data(), tail.size())) return fail(error, "not a zip file");
    size_t end = std::string::npos;
    for (size_t i = tail.size() - 22 + 1; i-- > 0;) {
        if (get32(&tail[i]) == kEnd) {
            end = i;
            break;
        }
    }
    if (end == std::string::npos) return fail(error, "not a zip file");
    const uint8_t* e = &tail[end];
    const uint16_t count = get16(e + 10);
    const uint32_t dirSize = get32(e + 12), dirAt = get32(e + 16);
    if (get16(e + 4) != 0 || get16(e + 6) != 0 || count != get16(e + 8)) return fail(error, "a zip in parts");
    if (count == 0xffff || dirAt == 0xffffffff) return fail(error, "a Zip64 file (too large)");
    if (count > maxEntries) return fail(error, "too many files in the zip");
    std::vector<uint8_t> dir(dirSize);
    if (!in.read(dirAt, dir.data(), dir.size())) return fail(error, "the zip is cut short");
    size_t p = 0;
    for (uint16_t i = 0; i < count; ++i) {
        if (p + 46 > dir.size() || get32(&dir[p]) != kCentralHeader) return fail(error, "the zip's list is broken");
        const uint8_t* h = &dir[p];
        Entry en;
        en.madeBy = get16(h + 4);
        en.flags = get16(h + 8);
        en.method = get16(h + 10);
        en.crc = get32(h + 16);
        en.packed = get32(h + 20);
        en.size = get32(h + 24);
        const size_t nameLen = get16(h + 28), extra = get16(h + 30), comment = get16(h + 32);
        en.external = get32(h + 38);
        en.offset = get32(h + 42);
        if (p + 46 + nameLen > dir.size()) return fail(error, "the zip's list is broken");
        en.name.assign(reinterpret_cast<const char*>(h + 46), nameLen);
        if (en.packed == 0xffffffff || en.size == 0xffffffff || en.offset == 0xffffffff)
            return fail(error, "a Zip64 file (too large)");
        out.push_back(std::move(en));
        p += 46 + nameLen + extra + comment;
    }
    return true;
}

bool reservedName(const std::string& part) {
    // Windows' device names, with or without an extension.
    std::string base = toLower(part.substr(0, part.find('.')));
    static const char* const devices[] = {"con",  "prn",  "aux",  "nul",  "com1", "com2", "com3", "com4",
                                          "com5", "com6", "com7", "com8", "com9", "lpt1", "lpt2", "lpt3",
                                          "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9"};
    return std::find(std::begin(devices), std::end(devices), base) != std::end(devices);
}

// Unpacks one entry's data into `path`, checking its size and CRC.
bool unpackEntry(Input& in, const Entry& en, const fs::path& path, const ZipLimits& limits, uint64_t& written,
                 uint64_t total, const std::function<bool(uint64_t, uint64_t)>& progress, std::string* error) {
    uint8_t local[30];
    if (!in.read(en.offset, local, sizeof local) || get32(local) != kLocalHeader)
        return fail(error, en.name + ": its entry is broken");
    uint64_t at = uint64_t(en.offset) + 30 + get16(local + 26) + get16(local + 28);
    if (at + en.packed > in.size()) return fail(error, en.name + ": cut short");
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return fail(error, en.name + ": cannot be written");

    std::vector<uint8_t> source(kChunk), sink(kChunk);
    uint32_t crc = uint32_t(crc32(0, nullptr, 0));
    uint64_t done = 0, left = en.packed;
    const auto emit = [&](const uint8_t* data, size_t n) {
        done += n;
        written += n;
        if (done > en.size) return fail(error, en.name + ": larger than it says");
        crc = uint32_t(crc32(crc, data, uInt(n)));
        out.write(reinterpret_cast<const char*>(data), std::streamsize(n));
        if (!out) return fail(error, en.name + ": cannot be written");
        if (progress && !progress(written, total)) return fail(error, "stopped");
        return true;
    };
    if (en.method == 0) {
        while (left > 0) {
            const size_t n = size_t(std::min<uint64_t>(left, kChunk));
            if (!in.read(at, source.data(), n)) return fail(error, en.name + ": cut short");
            at += n, left -= n;
            if (!emit(source.data(), n)) return false;
        }
    } else {
        z_stream z{};
        if (inflateInit2(&z, -MAX_WBITS) != Z_OK) return fail(error, "zlib");
        int status = Z_OK;
        while (status != Z_STREAM_END) {
            if (z.avail_in == 0) {
                const size_t n = size_t(std::min<uint64_t>(left, kChunk));
                if (n == 0 || !in.read(at, source.data(), n)) {
                    inflateEnd(&z);
                    return fail(error, en.name + ": cut short");
                }
                at += n, left -= n;
                z.next_in = source.data();
                z.avail_in = uInt(n);
            }
            z.next_out = sink.data();
            z.avail_out = uInt(sink.size());
            status = ::inflate(&z, Z_NO_FLUSH);
            if (status != Z_OK && status != Z_STREAM_END) {
                inflateEnd(&z);
                return fail(error, en.name + ": not a deflate stream");
            }
            if (!emit(sink.data(), sink.size() - z.avail_out)) {
                inflateEnd(&z);
                return false;
            }
        }
        inflateEnd(&z);
    }
    if (done != en.size || crc != en.crc) return fail(error, en.name + ": damaged (size or CRC)");
    (void)limits;
    return true;
}

} // namespace

bool safeZipName(const std::string& name) {
    if (name.empty() || name.size() > 400 || name.front() == '/') return false;
    for (const char c : name) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u < 0x20 || u > 0x7e) return false;  // printable ASCII only
        if (std::string("\\:*?\"<>|").find(c) != std::string::npos) return false;
    }
    std::string body = name.back() == '/' ? name.substr(0, name.size() - 1) : name;
    size_t from = 0;
    while (from <= body.size()) {
        const size_t slash = body.find('/', from);
        const std::string part = body.substr(from, slash == std::string::npos ? std::string::npos : slash - from);
        if (part.empty() || part == "." || part == "..") return false;
        if (part.back() == '.' || part.back() == ' ' || reservedName(part)) return false;
        if (slash == std::string::npos) break;
        from = slash + 1;
    }
    return true;
}

bool unpackZip(const std::string& zipPath, const std::string& dest, const ZipLimits& limits, std::string* error,
               const std::function<bool(uint64_t, uint64_t)>& progress) {
    Input in(zipPath);
    if (!in.ok()) return fail(error, "cannot open the zip");
    std::vector<Entry> entries;
    if (!readDirectory(in, entries, limits.maxEntries, error)) return false;

    // Every name and size checked before anything is written.
    std::set<std::string> files, folders;  // lower case, without a trailing '/'
    uint64_t total = 0;
    for (const Entry& en : entries) {
        if (!safeZipName(en.name)) return fail(error, "an unsafe name in the zip: " + en.name);
        if (en.flags & 1) return fail(error, en.name + ": encrypted");
        if (en.method != 0 && en.method != 8) return fail(error, en.name + ": packed in an unknown way");
        const unsigned host = en.madeBy >> 8, type = (en.external >> 16) & 0xf000;
        if (host == 3 && type != 0 && type != 0x8000 && type != 0x4000) return fail(error, en.name + ": a link");
        if (!en.folder() && en.size > uint64_t(en.packed) * limits.maxRatio + 1024)
            return fail(error, en.name + ": packed too tightly to trust");
        total += en.size;
        if (total > limits.maxBytes) return fail(error, "the zip unpacks too large");
        std::string key = toLower(en.folder() ? en.name.substr(0, en.name.size() - 1) : en.name);
        // Its folders, and no file where a folder is.
        for (size_t s = key.find('/'); s != std::string::npos; s = key.find('/', s + 1))
            folders.insert(key.substr(0, s));
        if (en.folder()) {
            folders.insert(key);
        } else if (!files.insert(key).second) {
            return fail(error, "two files of the same name (case ignored): " + en.name);
        }
    }
    for (const std::string& f : files) {
        if (folders.count(f)) return fail(error, "a file and a folder of the same name: " + f);
    }

    std::error_code ec;
    const fs::path root = fs::path(dest);
    if (isFolder(root) || fs::exists(root, ec)) return fail(error, "the folder to unpack into is there already");
    std::string why;
    if (!makeFolders(root, &why)) return fail(error, "cannot make " + why);
    uint64_t written = 0;
    for (const Entry& en : entries) {
        const fs::path path = root / fs::path(en.folder() ? en.name.substr(0, en.name.size() - 1) : en.name);
        // Its folders (core/folders.h: the Vita's own calls there); a failure
        // names the folder and the system's reason.
        if (!makeFolders(en.folder() ? path : path.parent_path(), &why)) {
            removeFolder(root);
            return fail(error, "cannot make the folder " + why);
        }
        if (en.folder()) continue;
        if (!unpackEntry(in, en, path, limits, written, total, progress, error)) {
            removeFolder(root);
            return false;
        }
    }
    return true;
}

bool writeZip(const std::string& zipPath, const std::vector<std::pair<std::string, std::vector<uint8_t>>>& files) {
    std::vector<uint8_t> out, dir;
    for (const auto& [name, data] : files) {
        uLongf packedSize = compressBound(uLong(data.size()));
        std::vector<uint8_t> packed(packedSize);
        // Raw deflate: compress2's zlib stream without its 2-byte head and 4-byte tail.
        if (compress2(packed.data(), &packedSize, data.data(), uLong(data.size()), 9) != Z_OK) return false;
        packed.assign(packed.begin() + 2, packed.begin() + std::ptrdiff_t(packedSize) - 4);
        const uint32_t crc = uint32_t(crc32(0, data.data(), uInt(data.size())));
        const uint32_t offset = uint32_t(out.size());
        put32(out, kLocalHeader);
        put16(out, 20), put16(out, 0), put16(out, 8), put16(out, 0), put16(out, 0x21);
        put32(out, crc), put32(out, uint32_t(packed.size())), put32(out, uint32_t(data.size()));
        put16(out, uint32_t(name.size())), put16(out, 0);
        out.insert(out.end(), name.begin(), name.end());
        out.insert(out.end(), packed.begin(), packed.end());
        put32(dir, kCentralHeader);
        put16(dir, 20), put16(dir, 20), put16(dir, 0), put16(dir, 8), put16(dir, 0), put16(dir, 0x21);
        put32(dir, crc), put32(dir, uint32_t(packed.size())), put32(dir, uint32_t(data.size()));
        put16(dir, uint32_t(name.size())), put16(dir, 0), put16(dir, 0), put16(dir, 0), put16(dir, 0);
        put32(dir, 0), put32(dir, offset);
        dir.insert(dir.end(), name.begin(), name.end());
    }
    const uint32_t dirAt = uint32_t(out.size());
    out.insert(out.end(), dir.begin(), dir.end());
    put32(out, kEnd);
    put16(out, 0), put16(out, 0), put16(out, uint32_t(files.size())), put16(out, uint32_t(files.size()));
    put32(out, uint32_t(dir.size())), put32(out, dirAt), put16(out, 0);
    std::ofstream file(fs::path(zipPath), std::ios::binary | std::ios::trunc);
    file.write(reinterpret_cast<const char*>(out.data()), std::streamsize(out.size()));
    return bool(file);
}

} // namespace core
