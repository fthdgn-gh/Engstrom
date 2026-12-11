#include "assets/frontend/profile_save.h"

#include "core/byte_reader.h"

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace assets {

namespace {

constexpr size_t kEntry = 0x84;  // a directory entry: 0x80 bytes of name, then the size
constexpr size_t kNameBytes = 0x80;
constexpr int kCarLocks = int(kSavedCars), kLocationLocks = 109;

uint32_t u32(const std::vector<uint8_t>& d, size_t at) {
    uint32_t v;
    std::memcpy(&v, d.data() + at, 4);
    return v;
}

} // namespace

uint64_t saveChecksum(const uint8_t* data, size_t size) {
    uint64_t h = 0x5a5a5a5a5a5a5a5aull;
    for (size_t i = 0; i < size; ++i) h = ((h << 1) | (h >> 63)) ^ data[i];
    return h;
}

std::map<std::string, std::vector<uint8_t>> parseSaveSet(const std::vector<uint8_t>& data) {
    // [count][directory offset] sections... directory (count entries) checksum
    if (data.size() < 16) throw core::ParseError("save: too short");
    const uint32_t count = u32(data, 0), directory = u32(data, 4);
    if (directory < 8 || uint64_t(directory) + uint64_t(count) * kEntry + 8 != data.size())
        throw core::ParseError("save: the directory does not end the file");
    std::map<std::string, std::vector<uint8_t>> sections;
    size_t at = 8;
    for (uint32_t i = 0; i < count; ++i) {
        const size_t entry = directory + i * kEntry;
        const char* name = reinterpret_cast<const char*>(data.data() + entry);
        const std::string key = core::fixedText(name, kNameBytes);
        const uint32_t size = u32(data, entry + kNameBytes);
        if (at + size > directory) throw core::ParseError("save: section " + key + " runs past the directory");
        sections[key] =
            std::vector<uint8_t>(data.begin() + std::ptrdiff_t(at), data.begin() + std::ptrdiff_t(at + size));
        at += size;
    }
    if (at != directory) throw core::ParseError("save: the sections do not fill the space before the directory");
    uint64_t stored;
    std::memcpy(&stored, data.data() + data.size() - 8, 8);
    if (saveChecksum(data.data() + 8, directory - 8) != stored) throw core::ParseError("save: wrong checksum");
    return sections;
}

std::vector<uint8_t> writeSaveSet(const std::map<std::string, std::vector<uint8_t>>& sections) {
    std::vector<uint8_t> out(8, 0);
    const auto put = [&](uint32_t v) {
        const uint8_t b[4] = {uint8_t(v), uint8_t(v >> 8), uint8_t(v >> 16), uint8_t(v >> 24)};
        out.insert(out.end(), b, b + 4);
    };
    for (const auto& [name, data] : sections) out.insert(out.end(), data.begin(), data.end());
    const uint32_t directory = uint32_t(out.size());
    const uint32_t count = uint32_t(sections.size());
    std::memcpy(out.data(), &count, 4);
    std::memcpy(out.data() + 4, &directory, 4);
    for (const auto& [name, data] : sections) {
        uint8_t entry[kNameBytes] = {};
        std::memcpy(entry, name.data(), std::min(name.size(), kNameBytes - 1));
        out.insert(out.end(), entry, entry + kNameBytes);
        put(uint32_t(data.size()));
    }
    const uint64_t sum = saveChecksum(out.data() + 8, directory - 8);
    for (int i = 0; i < 8; ++i) out.push_back(uint8_t(sum >> (8 * i)));
    return out;
}

std::vector<uint8_t> writeArcadeSave(const ArcadeSave& s) {
    std::vector<uint8_t> out;
    const auto put = [&](uint32_t v) {
        const uint8_t b[4] = {uint8_t(v), uint8_t(v >> 8), uint8_t(v >> 16), uint8_t(v >> 24)};
        out.insert(out.end(), b, b + 4);
    };
    for (const auto& series : s.series) {
        for (const ArcadeSave::Race& r : series) {
            put(r.locked ? 1 : 0);
            put(r.completed ? 1 : 0);
        }
    }
    for (int i = 0; i < kCarLocks; ++i) put(size_t(i) < s.carLocked.size() && !s.carLocked[size_t(i)] ? 0 : 1);
    for (int i = 0; i < kLocationLocks; ++i)
        put(size_t(i) < s.locationLocked.size() && !s.locationLocked[size_t(i)] ? 0 : 1);
    put(s.developerOpen ? 1 : 0);
    put(s.extremeOpen ? 1 : 0);
    return out;
}

ArcadeSave parseArcadeSave(const std::vector<uint8_t>& data) {
    // int32 each: per series 5 x (locked, completed); the locks; two flags.
    constexpr size_t kFixed = (kCarLocks + kLocationLocks + 2) * 4, kSeries = 5 * 2 * 4;
    if (data.size() < kFixed || (data.size() - kFixed) % kSeries != 0)
        throw core::ParseError("ArcadeUnlock.sav: size " + std::to_string(data.size()) + " fits no series count");
    ArcadeSave s;
    size_t at = 0;
    const auto next = [&] {
        const uint32_t v = u32(data, at);
        at += 4;
        return v;
    };
    s.series.resize((data.size() - kFixed) / kSeries);
    for (auto& series : s.series) {
        for (ArcadeSave::Race& r : series) {
            r.locked = next() != 0;
            r.completed = next() != 0;
        }
    }
    for (int i = 0; i < kCarLocks; ++i) s.carLocked.push_back(next() != 0);
    for (int i = 0; i < kLocationLocks; ++i) s.locationLocked.push_back(next() != 0);
    s.developerOpen = next() != 0;
    s.extremeOpen = next() != 0;
    return s;
}

std::string parseProfileName(const std::vector<uint8_t>& data) {
    std::string name;
    for (size_t i = 4; i + 1 < data.size(); i += 2) {
        const uint32_t c = uint32_t(data[i]) | (uint32_t(data[i + 1]) << 8);
        if (c == 0) break;
        // As UTF-8.
        if (c < 0x80) {
            name += char(c);
        } else if (c < 0x800) {
            name += char(0xc0 | (c >> 6));
            name += char(0x80 | (c & 0x3f));
        } else {
            name += char(0xe0 | (c >> 12));
            name += char(0x80 | ((c >> 6) & 0x3f));
            name += char(0x80 | (c & 0x3f));
        }
    }
    return name;
}

std::vector<uint8_t> writeProfileName(const std::string& name) {
    const float version = 1.38f;
    uint32_t bits = 0;
    std::memcpy(&bits, &version, 4);
    std::vector<uint8_t> out;
    for (int i = 0; i < 4; ++i) out.push_back(uint8_t(bits >> (8 * i)));
    for (const char c : name) {
        out.push_back(uint8_t(c));
        out.push_back(0);
    }
    out.push_back(0);
    out.push_back(0);
    return out;
}

namespace {

// The account's fields: offset and size in bytes (UTF-16, the last
// character a 0).
struct TextField {
    size_t at, bytes;
};
constexpr TextField kNick{0x06f, 0x3e}, kEmail{0x0ad, 0x66}, kPassword{0x113, 0x3e};

std::string readField(const std::vector<uint8_t>& s, TextField f) {
    std::string out;
    for (size_t i = f.at; i + 1 < f.at + f.bytes && i + 1 < s.size(); i += 2) {
        const uint16_t c = uint16_t(s[i] | s[i + 1] << 8);
        if (c == 0) break;
        out += char(c & 0xff);
    }
    return out;
}

void writeField(std::vector<uint8_t>& s, TextField f, const std::string& text) {
    const size_t most = f.bytes / 2 - 1;
    for (size_t k = 0; k < f.bytes; ++k) s[f.at + k] = 0;
    for (size_t k = 0; k < text.size() && k < most; ++k) s[f.at + 2 * k] = uint8_t(text[k]);
}

} // namespace

OnlineAccount readOnlineAccount(const std::vector<uint8_t>& settings) {
    return {readField(settings, kNick), readField(settings, kEmail), readField(settings, kPassword)};
}

bool writeOnlineAccount(std::vector<uint8_t>& settings, const OnlineAccount& account) {
    if (settings.size() < kPassword.at + kPassword.bytes) return false;
    writeField(settings, kNick, account.nick);
    writeField(settings, kEmail, account.email);
    writeField(settings, kPassword, account.password);
    return true;
}

namespace {

// The arcade choices' fields (docs/formats/saves.md): CREATE's record at
// 0x165 (its name, 0x169, written by the game when hosting, left as it is
// here), SEARCH's at 0x19d.
constexpr size_t kArcadeAccess = 0x165, kArcadeGroup = 0x191, kArcadeMods = 0x195, kArcadeCollision = 0x199,
                 kSearchFirst = 0x19d, kArcadeEnd = 0x1b1;

int32_t readI32(const std::vector<uint8_t>& s, size_t at) {
    return int32_t(uint32_t(s[at]) | uint32_t(s[at + 1]) << 8 | uint32_t(s[at + 2]) << 16 | uint32_t(s[at + 3]) << 24);
}

void writeI32(std::vector<uint8_t>& s, size_t at, int32_t v) {
    for (int k = 0; k < 4; ++k) s[at + size_t(k)] = uint8_t(uint32_t(v) >> (8 * k));
}

} // namespace

OnlineArcadeChoices readOnlineArcade(const std::vector<uint8_t>& settings) {
    OnlineArcadeChoices c;
    if (settings.size() < kArcadeEnd) return c;
    c.access = readI32(settings, kArcadeAccess);
    c.group = readI32(settings, kArcadeGroup);
    c.mods = readI32(settings, kArcadeMods);
    c.collision = readI32(settings, kArcadeCollision);
    int* search[] = {&c.minPlayers, &c.status, &c.searchGroup, &c.searchMods, &c.searchCollision};
    for (size_t k = 0; k < 5; ++k) *search[k] = readI32(settings, kSearchFirst + 4 * k);
    return c;
}

bool writeOnlineArcade(std::vector<uint8_t>& settings, const OnlineArcadeChoices& c) {
    if (settings.size() < kArcadeEnd) return false;
    writeI32(settings, kArcadeAccess, c.access);
    writeI32(settings, kArcadeGroup, c.group);
    writeI32(settings, kArcadeMods, c.mods);
    writeI32(settings, kArcadeCollision, c.collision);
    const int search[] = {c.minPlayers, c.status, c.searchGroup, c.searchMods, c.searchCollision};
    for (size_t k = 0; k < 5; ++k) writeI32(settings, kSearchFirst + 4 * k, search[k]);
    return true;
}

namespace {

// CREATE's fields: ACCESS, then (after its name and two unread values) the
// rest from 0x1dd; SEARCH's nine from 0x1f9.
constexpr size_t kCareerCreate[8] = {0x1b1, 0x1dd, 0x1e1, 0x1e5, 0x1e9, 0x1ed, 0x1f1, 0x1f5};
constexpr size_t kCareerSearch = 0x1f9, kCareerEnd = 0x21d;

} // namespace

OnlineCareerChoices readOnlineCareer(const std::vector<uint8_t>& settings) {
    OnlineCareerChoices c;
    if (settings.size() < kCareerEnd) return c;
    for (size_t k = 0; k < c.create.size(); ++k) c.create[k] = readI32(settings, kCareerCreate[k]);
    for (size_t k = 0; k < c.search.size(); ++k) c.search[k] = readI32(settings, kCareerSearch + 4 * k);
    return c;
}

bool writeOnlineCareer(std::vector<uint8_t>& settings, const OnlineCareerChoices& c) {
    if (settings.size() < kCareerEnd) return false;
    for (size_t k = 0; k < c.create.size(); ++k) writeI32(settings, kCareerCreate[k], c.create[k]);
    for (size_t k = 0; k < c.search.size(); ++k) writeI32(settings, kCareerSearch + 4 * k, c.search[k]);
    return true;
}

std::vector<uint8_t> newProfileSettings(const std::string& crew, int logo, bool kph) {
    // docs/formats/saves.md, "settings.dat": the game's defaults for a new
    // driver, field by field.
    std::vector<uint8_t> out(kSettingsSize, 0);
    const auto i32 = [&](size_t at, int32_t v) {
        for (int k = 0; k < 4; ++k) out[at + size_t(k)] = uint8_t(uint32_t(v) >> (8 * k));
    };
    const auto f32 = [&](size_t at, float v) {
        int32_t bits = 0;
        std::memcpy(&bits, &v, 4);
        i32(at, bits);
    };
    f32(0x000, 0.9f);   // MUSIC
    f32(0x004, 0.75f);  // SFX
    f32(0x008, 1.0f);   // SPEECH
    i32(0x00c, 1);      // sound mode
    f32(0x010, 3.0f);   // custom race: time limit (minutes), laps, cars
    i32(0x014, 3);
    i32(0x018, 2);
    i32(0x01c, 1);     // (not decoded)
    i32(0x020, logo);  // the crew's logo
    i32(0x028, 1);     // TRACK MAP, DRIVER AID INFO, AUTO-GEARS (players 1, 2)
    i32(0x02c, 1);
    i32(0x030, 1);
    i32(0x034, 1);
    i32(0x040, kph ? 0 : 1);  // UNITS
    i32(0x044, 1);            // online: the local user shown as online
    i32(0x058, 2);            // custom race: time of day, weather
    i32(0x05c, 1);
    // The crew's name: 15 bytes, a 0 after it when shorter (the game reads
    // the 15 into a zeroed buffer of 16).
    for (size_t k = 0; k < crew.size() && k < 15; ++k) out[0x060 + k] = uint8_t(crew[k]);
    for (size_t k = 0x151; k < 0x161; ++k) out[k] = 0xff;  // SOUNDTRACKS: every track
    i32(0x161, 25);                                        // the tracks seen (the game leaves it unset)
    // The online lobbies' choices: arcade CREATE (LEVEL any, MODS 1,
    // COLLISION) and SEARCH (MIN_PLAYERS 1, the rest any); career CREATE
    // (TEAM_RACE, classes 7..0, COLLISION) and SEARCH.
    constexpr int32_t kAny = 9999;
    i32(0x191, kAny);
    i32(0x195, 1);
    i32(0x199, 1);
    i32(0x19d, 1);
    for (size_t at = 0x1a1; at < 0x1b1; at += 4) i32(at, kAny);
    i32(0x1dd, 1);
    i32(0x1e1, 7);
    i32(0x1f5, 1);
    const int32_t careerSearch[9] = {1, kAny, kAny, 7, 0, kAny, kAny, 0, kAny};
    for (size_t k = 0; k < 9; ++k) i32(0x1f9 + 4 * k, careerSearch[k]);
    i32(0x21d, 1);  // USE FORCE FEEDBACK (and its second value)
    i32(0x221, 1);
    f32(0x22d, 0.5f);  // FORCE FEEDBACK strength
    f32(0x231, 0.5f);
    i32(0x235, 1);  // (not decoded)
    i32(0x239, 1);
    f32(0x23d, 0.5f);  // STEERING SENSITIVITY
    f32(0x241, 0.5f);
    // The crew's car scheme: white base and pearl, black metallic, shines
    // 0.5 and 0.1, the rest unset (-1) or 0.
    const uint32_t scheme[17] = {0xffffffffu, 0xff000000u, 0xffffffffu, 0,           0,           0xffffffffu,
                                 0xffffffffu, 0,           0,           0xffffffffu, 0xffffffffu, 0xffffffffu,
                                 0xffffffffu, 0,           0xffffffffu, 0xffffffffu, 0xffffffffu};
    for (size_t k = 0; k < 17; ++k) i32(0x245 + 4 * k, int32_t(scheme[k]));
    f32(0x245 + 4 * 3, 0.5f);
    f32(0x245 + 4 * 4, 0.1f);
    // VOICE: no input or output device.
    for (const size_t at : {size_t(0x28d), size_t(0x2cd)}) std::memcpy(&out[at], "none", 4);
    return out;
}

std::string profileFolderName(const std::string& name) {
    std::string folder = "P" + name;
    for (char& c : folder) {
        if (c == ' ') c = '_';
    }
    return folder;
}

} // namespace assets
