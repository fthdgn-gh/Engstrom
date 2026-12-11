#include "game/career/career_added_cars.h"

#include "core/byte_reader.h"
#include "core/log.h"
#include "game/career/career_cars.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <map>
#include <string>

namespace game::career {

namespace {

constexpr uint32_t kToolMagic = 0x4343314A;  // "J1CC"
constexpr uint32_t kToolVersion = 1;
constexpr uint32_t kToolHeader = 20;  // magic, version, car count, data size, CRC-32
constexpr uint32_t kPerCar = 2 * kSlots + 2;
constexpr uint32_t kAddedVersion = 1;

uint32_t crc32(const uint8_t* data, size_t size) {
    // The common CRC-32 (reflected, 0xEDB88320; zlib's).
    static const std::array<uint32_t, 256> table = [] {
        std::array<uint32_t, 256> t{};
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < size; ++i) c = table[(c ^ data[i]) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

void putU32(std::vector<uint8_t>& out, uint32_t v) {
    for (int i = 0; i < 4; ++i) out.push_back(uint8_t(v >> (8 * i)));
}

// A car's four values as a new career gives them.
struct CarUnlocks {
    std::array<int8_t, kSlots> parts{}, visual{};
    int8_t paint = -1;
    uint8_t place = 0;
};

CarUnlocks newCareerUnlocks(const CareerData& data) {
    PlayerState p;
    p.partUnlocks[0].fill(-1);
    p.visualUnlocks[0].fill(-1);
    p.paintUnlock[0] = -1;
    p.unlockPlace[0] = 0;
    giveUnlocks(p, 0, 9, data);
    return {p.partUnlocks[0], p.visualUnlocks[0], p.paintUnlock[0], p.unlockPlace[0]};
}

CarUnlocks unlocksOf(const PlayerState& p, int car) {
    return {p.partUnlocks[size_t(car)], p.visualUnlocks[size_t(car)], p.paintUnlock[size_t(car)],
            p.unlockPlace[size_t(car)]};
}

void setUnlocks(PlayerState& p, int car, const CarUnlocks& u) {
    p.partUnlocks[size_t(car)] = u.parts;
    p.visualUnlocks[size_t(car)] = u.visual;
    p.paintUnlock[size_t(car)] = u.paint;
    p.unlockPlace[size_t(car)] = u.place;
}

} // namespace

std::optional<std::vector<uint8_t>> writeToolCarsEntry(const PlayerState& player, const CareerData& data) {
    if (data.toolCars <= 0) return std::nullopt;
    const CarUnlocks fresh = newCareerUnlocks(data);
    std::vector<CarUnlocks> cars(size_t(kToolCarSlots), fresh);
    for (int i = 0; i < data.toolCars && i < kToolCarSlots; ++i) {
        if (size_t(kCarTable + i) < player.unlockPlace.size()) cars[size_t(i)] = unlocksOf(player, kCarTable + i);
    }
    // The plugin's order: every car's parts, then visuals, paint, place.
    std::vector<uint8_t> body;
    body.reserve(size_t(kToolCarSlots) * kPerCar);
    for (const CarUnlocks& c : cars) body.insert(body.end(), c.parts.begin(), c.parts.end());
    for (const CarUnlocks& c : cars) body.insert(body.end(), c.visual.begin(), c.visual.end());
    for (const CarUnlocks& c : cars) body.push_back(uint8_t(c.paint));
    for (const CarUnlocks& c : cars) body.push_back(c.place);
    std::vector<uint8_t> out;
    putU32(out, kToolMagic);
    putU32(out, kToolVersion);
    putU32(out, uint32_t(kToolCarSlots));
    putU32(out, uint32_t(body.size()));
    putU32(out, crc32(body.data(), body.size()));
    out.insert(out.end(), body.begin(), body.end());
    return out;
}

bool readToolCarsEntry(PlayerState& player, const CareerData& data, const std::vector<uint8_t>& entry) {
    if (entry.size() < kToolHeader) return false;
    core::ByteReader r(entry, kToolCarsEntry);
    const uint32_t magic = r.u32(), version = r.u32(), count = r.u32(), size = r.u32(), crc = r.u32();
    if (magic != kToolMagic || version != kToolVersion || count == 0 || count > 256 || size != count * kPerCar ||
        entry.size() < kToolHeader + size || crc32(entry.data() + kToolHeader, size) != crc)
        return false;
    const uint8_t* body = entry.data() + kToolHeader;
    for (uint32_t i = 0; i < count && int(i) < data.toolCars; ++i) {
        const size_t car = size_t(kCarTable) + i;
        if (car >= player.unlockPlace.size()) break;
        std::memcpy(player.partUnlocks[car].data(), body + i * kSlots, kSlots);
        std::memcpy(player.visualUnlocks[car].data(), body + (count + i) * kSlots, kSlots);
        player.paintUnlock[car] = int8_t(body[2 * count * kSlots + i]);
        player.unlockPlace[car] = body[2 * count * kSlots + count + i];
    }
    return true;
}

std::vector<uint8_t> writeAddedCars(const CareerState& state, const CareerData& data) {
    std::vector<uint8_t> out;
    putU32(out, kAddedVersion);
    const size_t cars = std::min(data.cars.size(), state.player.unlockPlace.size());
    putU32(out, uint32_t(cars > size_t(kCarTable) ? cars - size_t(kCarTable) : 0));
    for (size_t car = size_t(kCarTable); car < cars; ++car) {
        const std::string& id = data.cars[car].id;
        putU32(out, uint32_t(car));
        putU32(out, uint32_t(id.size()));
        out.insert(out.end(), id.begin(), id.end());
        const CarUnlocks u = unlocksOf(state.player, int(car));
        out.insert(out.end(), u.parts.begin(), u.parts.end());
        out.insert(out.end(), u.visual.begin(), u.visual.end());
        out.push_back(uint8_t(u.paint));
        out.push_back(u.place);
    }
    return out;
}

bool readAddedCars(CareerState& state, const CareerData& data, const std::vector<uint8_t>& section) {
    std::map<int, int> renumber;  // the save's number -> this install's (0 none)
    try {
        core::ByteReader r(section, kAddedCarsSection);
        if (r.u32() != kAddedVersion) return false;
        const uint32_t count = r.u32();
        if (count > 4096) return false;
        for (uint32_t i = 0; i < count; ++i) {
            const int number = int(r.u32());
            const uint32_t length = r.u32();
            if (length > 256) return false;
            const std::vector<uint8_t> idBytes = r.bytes(length);
            CarUnlocks u;
            const std::vector<uint8_t> parts = r.bytes(kSlots), visual = r.bytes(kSlots), rest = r.bytes(2);
            std::memcpy(u.parts.data(), parts.data(), kSlots);
            std::memcpy(u.visual.data(), visual.data(), kSlots);
            u.paint = int8_t(rest[0]);
            u.place = rest[1];
            const int car = data.carIndex(std::string(idBytes.begin(), idBytes.end()));
            renumber[number] = car >= kCarTable ? car : 0;
            if (car >= kCarTable && size_t(car) < state.player.unlockPlace.size()) setUnlocks(state.player, car, u);
        }
    } catch (const std::exception& e) {
        core::logWarning(std::string("career: the added cars' section cannot be read: ") + e.what());
        return false;
    }
    // The save's numbers past the game's, as this install numbers them.
    const auto now = [&](int number) {
        if (number < kCarTable) return number;
        const auto it = renumber.find(number);
        return it == renumber.end() ? 0 : it->second;
    };
    for (StockCar& s : state.dealer.stock) s.car = now(s.car);
    for (Event& e : state.events) e.model = now(e.model);
    return true;
}

namespace {

constexpr uint32_t kGearboxMagic = 0x4247314A;  // "J1GB"
constexpr uint32_t kGearboxHeader = 16;         // magic, version (1), count, CRC-32
constexpr uint32_t kGearboxRecord = 36;         // place (16 bits), fitted, bought, the record's name (32)
constexpr uint32_t kGearboxName = 32;

std::string recordName(const CarRecord& r, size_t most) {
    const auto end = std::find(r.name.begin(), r.name.end(), '\0');
    return std::string(r.name.begin(), end).substr(0, most);
}

} // namespace

bool hasGearboxVariants(const CareerState& state) {
    return std::any_of(state.garage.begin(), state.garage.end(),
                       [](const CarRecord& r) { return r.gearboxFitted != 0 || r.gearboxOwned != 0; });
}

std::vector<uint8_t> writeGearboxEntry(const CareerState& state) {
    std::vector<uint8_t> body;
    uint32_t count = 0;
    for (size_t i = 0; i < state.garage.size(); ++i) {
        const CarRecord& r = state.garage[i];
        if (r.gearboxFitted == 0 && r.gearboxOwned == 0) continue;
        body.push_back(uint8_t(i));
        body.push_back(uint8_t(i >> 8));
        body.push_back(r.gearboxFitted);
        body.push_back(r.gearboxOwned);
        const std::string name = recordName(r, kGearboxName - 1);
        std::array<uint8_t, kGearboxName> field{};
        std::memcpy(field.data(), name.data(), name.size());
        body.insert(body.end(), field.begin(), field.end());
        ++count;
    }
    std::vector<uint8_t> out;
    putU32(out, kGearboxMagic);
    putU32(out, 1);
    putU32(out, count);
    putU32(out, crc32(body.data(), body.size()));
    out.insert(out.end(), body.begin(), body.end());
    return out;
}

bool readGearboxEntry(CareerState& state, const std::vector<uint8_t>& entry) {
    if (entry.size() < kGearboxHeader) return false;
    core::ByteReader r(entry, kGearboxEntry);
    const uint32_t magic = r.u32(), version = r.u32(), count = r.u32(), crc = r.u32();
    if (magic != kGearboxMagic || version != 1 || count > 1024 ||
        entry.size() < kGearboxHeader + size_t(count) * kGearboxRecord ||
        crc32(entry.data() + kGearboxHeader, size_t(count) * kGearboxRecord) != crc)
        return false;
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t* at = entry.data() + kGearboxHeader + size_t(i) * kGearboxRecord;
        const size_t place = size_t(at[0]) | size_t(at[1]) << 8;
        const char* name = reinterpret_cast<const char*>(at + 4);
        const std::string saved = core::fixedText(name, kGearboxName);
        if (place >= state.garage.size() || recordName(state.garage[place], kGearboxName - 1) != saved) continue;
        state.garage[place].gearboxFitted = std::min<uint8_t>(at[2], 3);
        state.garage[place].gearboxOwned = uint8_t(at[3] & 7);
    }
    return true;
}

void applyAddedCars(CareerState& state, const CareerData& data, const AddedCarsSave& save) {
    if (save.gearboxes && !readGearboxEntry(state, *save.gearboxes))
        core::logWarning(std::string("career: ") + kGearboxEntry +
                         " does not check out: the cars keep their gearboxes");
    if (save.own && readAddedCars(state, data, *save.own)) return;
    if (save.toolEntry && !readToolCarsEntry(state.player, data, *save.toolEntry))
        core::logWarning(std::string("career: ") + kToolCarsEntry + " does not check out: its cars start anew");
}

} // namespace game::career
