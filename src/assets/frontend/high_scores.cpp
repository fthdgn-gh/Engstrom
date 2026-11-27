#include "assets/frontend/high_scores.h"

#include "core/byte_reader.h"
#include "core/config_file.h"
#include "core/game_files.h"
#include "core/text.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace assets {

namespace {

constexpr size_t kHeader = 8, kEntry = 40;
constexpr int kMaxSlots = 4096;

} // namespace

std::vector<LapRecord> parseHighScores(const std::vector<uint8_t>& data) {
    core::ByteReader r(data, "high scores");
    if (data.size() < kHeader || (data.size() - kHeader) % kEntry != 0) r.fail("not a lap records file");
    r.skip(kHeader);
    std::vector<LapRecord> records((data.size() - kHeader) / kEntry);
    for (LapRecord& rec : records) {
        // The holder's name, UTF-16 up to 16 characters, NUL-terminated (the
        // rest is whatever the game's buffer held), the time, then 4 bytes
        // (meaning open).
        const std::vector<uint8_t> name = r.bytes(32);
        size_t end = 0;
        while (end + 1 < name.size() && (name[end] | name[end + 1]) != 0) end += 2;
        const std::vector<uint8_t> utf16(name.begin(), name.begin() + std::ptrdiff_t(end));
        const std::vector<std::string> lines = core::utf16Lines(utf16);
        rec.holder = lines.empty() ? std::string() : lines.front();
        rec.time = r.f32();
        r.u32();
    }
    return records;
}

std::vector<std::string> parseRouteList(const std::string& text, const std::string& source) {
    std::vector<std::string> routes;
    for (const auto& [key, value] : core::parseConfig(text, source)) {
        const std::string slotText(key.str());
        char* end = nullptr;
        const long slot = std::strtol(slotText.c_str(), &end, 10);
        if (slotText.empty() || *end != '\0' || slot < 0 || slot >= kMaxSlots) {
            core::configError(value, source,
                              "expected <slot> = \"<world>\", the slot 0 to " + std::to_string(kMaxSlots - 1));
        }
        if (!value.is_string()) core::configError(value, source, "expected <slot> = \"<world>\"");
        if (size_t(slot) >= routes.size()) routes.resize(size_t(slot) + 1);
        routes[size_t(slot)] = core::configText(value);
    }
    return routes;
}

std::vector<std::string> readRouteList() {
    return readNumberedList("record-routes.toml");
}

std::vector<std::string> readNumberedList(const std::string& configName) {
    std::vector<std::string> routes;
    for (const core::GameFiles::ConfigText& layer : core::GameFiles::readConfigLayers(configName)) {
        const std::vector<std::string> some = parseRouteList(layer.text, layer.source);
        if (some.size() > routes.size()) routes.resize(some.size());
        for (size_t i = 0; i < some.size(); ++i) {
            if (!some[i].empty()) routes[i] = some[i];
        }
    }
    return routes;
}

namespace {

constexpr size_t kEntries = 109;  // the route table's

bool cruiseRoute(const std::string& world) {
    std::string lower = world;
    for (char& ch : lower) ch = char(std::tolower(static_cast<unsigned char>(ch)));
    return lower.find("cruise") != std::string::npos;
}

} // namespace

std::vector<uint8_t> emptyHighScores(const std::vector<std::string>& routes) {
    std::vector<uint8_t> file(kHeader + kEntry * kEntries, 0);
    for (size_t i = 0; i < kEntries; ++i) {
        const bool cruise = i < routes.size() && cruiseRoute(routes[i]);
        putHighScore(file, i, "-", cruise ? 0.0f : 300.0f, 0);
    }
    return file;
}

bool beatsRecord(bool cruise, float score, float stored) {
    return cruise ? score > stored : score < stored && score >= 1.0f;
}

bool putHighScore(std::vector<uint8_t>& file, size_t slot, const std::string& holder, float score, int car) {
    if (file.size() < kHeader + kEntry * kEntries || slot >= kEntries) return false;
    uint8_t* e = file.data() + kHeader + kEntry * slot;
    std::fill(e, e + kEntry, uint8_t(0));
    // The name in UTF-16, at most 15 characters and its 0 (the game leaves
    // whatever was in its buffer after them; the port 0).
    size_t n = 0;
    for (size_t i = 0; i < holder.size() && n < 15;) {
        uint32_t ch = static_cast<unsigned char>(holder[i]);
        int extra = ch >= 0xf0 ? 3 : ch >= 0xe0 ? 2 : ch >= 0xc0 ? 1 : 0;
        if (extra) ch &= 0x3fu >> extra;
        ++i;
        for (; extra > 0 && i < holder.size(); --extra, ++i)
            ch = (ch << 6) | (static_cast<unsigned char>(holder[i]) & 0x3fu);
        if (ch > 0xffff) ch = '?';
        e[2 * n] = uint8_t(ch);
        e[2 * n + 1] = uint8_t(ch >> 8);
        ++n;
    }
    std::memcpy(e + 0x20, &score, 4);
    const int32_t id = car;
    std::memcpy(e + 0x24, &id, 4);
    return true;
}

} // namespace assets
