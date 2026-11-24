#include "assets/frontend/high_scores.h"

#include "core/byte_reader.h"
#include "core/text.h"

#include <cstddef>
#include <sstream>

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

std::vector<std::string> parseRouteList(const std::string& text) {
    std::vector<std::string> routes;
    std::istringstream in(text);
    int number = 0;
    for (std::string line; std::getline(in, line);) {
        ++number;
        line = core::trim(line.substr(0, line.find('#')));
        if (line.empty()) continue;
        std::istringstream fields(line);
        int slot = -1;
        std::string world;
        if (!(fields >> slot >> world) || slot < 0 || slot >= kMaxSlots) {
            throw core::ParseError("record-routes.txt line " + std::to_string(number) + ": expected <slot> <world>");
        }
        if (size_t(slot) >= routes.size()) routes.resize(size_t(slot) + 1);
        routes[size_t(slot)] = world;
    }
    return routes;
}

} // namespace assets
