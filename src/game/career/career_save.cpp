#include "game/career/career_save.h"

#include "core/byte_reader.h"

#include <cstring>

namespace game::career {

namespace {

// docs/formats/saves.md, "CMSGlobal.sav": the parts in order, each a run of
// fixed-size fields.

class Writer {
public:
    std::vector<uint8_t> out;
    void bytes(const void* p, size_t n) {
        const auto* b = static_cast<const uint8_t*>(p);
        out.insert(out.end(), b, b + n);
    }
    void u8(uint8_t v) { out.push_back(v); }
    void u16(uint16_t v) { bytes(&v, 2); }  // the targets are little-endian, as the file
    void u32(uint32_t v) { bytes(&v, 4); }
    void i32(int32_t v) { bytes(&v, 4); }
    void f32(float v) { bytes(&v, 4); }
};

template <size_t N>
void readInto(core::ByteReader& r, std::array<uint8_t, N>& a) {
    const std::vector<uint8_t> b = r.bytes(N);
    std::memcpy(a.data(), b.data(), N);
}
template <size_t N>
void readInto(core::ByteReader& r, std::array<char, N>& a) {
    const std::vector<uint8_t> b = r.bytes(N);
    std::memcpy(a.data(), b.data(), N);
}
template <size_t N>
void readInto(core::ByteReader& r, std::array<int8_t, N>& a) {
    const std::vector<uint8_t> b = r.bytes(N);
    std::memcpy(a.data(), b.data(), N);
}
// The game's kCarTable entries of a per-car table (added cars' are not
// in CMSGlobal.sav).
template <typename T>
void readTable(core::ByteReader& r, std::vector<T>& v) {
    v.assign(size_t(kCarTable), T{});
    for (T& e : v) {
        const std::vector<uint8_t> b = r.bytes(sizeof(T));
        std::memcpy(&e, b.data(), sizeof(T));
    }
}
int16_t i16(core::ByteReader& r) {
    return int16_t(r.u16());
}

// Event records: 0x84 bytes each (docs/formats/saves.md, "Events").
Event readEvent(core::ByteReader& r) {
    Event e;
    readInto(r, e.raw);
    const std::vector<uint8_t> bytes(e.raw.begin(), e.raw.end());
    core::ByteReader b(bytes, r.sourceName());
    e.used = b.u8();
    e.closed = b.u8();
    e.hostChallenge = b.u8();
    e.pinkSlip = b.u8();
    e.prototype = b.u8();
    e.crewChallenge = b.u8();
    e.challenge = b.u8();
    e.date.day = b.u8();
    e.date.month = b.i32();
    e.host = b.u8();
    e.location = b.u8();
    b.seek(0x10);
    e.type = b.i32();
    e.fee = b.i32();
    e.purse = b.i32();
    EventRace& q = e.race;
    q.used = b.u8();
    q.unknown1 = b.u8();
    q.partsPrize = b.u8();
    b.seek(0x20);
    q.type = b.i32();
    q.teamRace = b.i32();
    q.maxCrews = b.u8();
    for (auto& c : q.crews) c = b.u8();
    q.crewCount = b.u8();
    q.driversPerCrew = b.u8();
    q.cars = b.u8();
    b.seek(0x38);
    q.routeId = b.i32();
    q.routeIndex = b.i32();
    q.laps = b.u8();
    b.seek(0x44);
    q.km = b.f32();
    for (auto& p : q.prizes) p = b.i32();
    e.racesMade = b.u8();
    e.currentRace = b.u8();
    for (auto& a : e.attending) a = b.u8();
    b.seek(0x60);
    e.country = b.i32();
    e.make = b.i32();
    e.model = b.i32();
    e.carClass = b.i32();
    e.partsPrizeOn = b.i32();
    e.prizeCategory = b.i32();
    e.prizePart = b.i32();
    e.timeOfDay = b.i32();
    e.weather = b.i32();
    return e;
}

void put(std::array<uint8_t, 0x84>& raw, size_t at, const void* p, size_t n) {
    std::memcpy(raw.data() + at, p, n);
}

void writeEvent(Writer& w, const Event& e) {
    std::array<uint8_t, 0x84> raw = e.raw;
    const uint8_t head[7] = {e.used, e.closed, e.hostChallenge, e.pinkSlip, e.prototype, e.crewChallenge, e.challenge};
    put(raw, 0x00, head, 7);
    const uint8_t day = uint8_t(e.date.day);
    put(raw, 0x07, &day, 1);
    put(raw, 0x08, &e.date.month, 4);
    put(raw, 0x0c, &e.host, 1);
    put(raw, 0x0d, &e.location, 1);
    put(raw, 0x10, &e.type, 4);
    put(raw, 0x14, &e.fee, 4);
    put(raw, 0x18, &e.purse, 4);
    const EventRace& q = e.race;
    put(raw, 0x1c, &q.used, 1);
    put(raw, 0x1d, &q.unknown1, 1);
    put(raw, 0x1e, &q.partsPrize, 1);
    put(raw, 0x20, &q.type, 4);
    put(raw, 0x24, &q.teamRace, 4);
    put(raw, 0x28, &q.maxCrews, 1);
    put(raw, 0x29, q.crews.data(), kCrews);
    put(raw, 0x32, &q.crewCount, 1);
    put(raw, 0x33, &q.driversPerCrew, 1);
    put(raw, 0x34, &q.cars, 1);
    put(raw, 0x38, &q.routeId, 4);
    put(raw, 0x3c, &q.routeIndex, 4);
    put(raw, 0x40, &q.laps, 1);
    put(raw, 0x44, &q.km, 4);
    put(raw, 0x48, q.prizes.data(), 12);
    put(raw, 0x54, &e.racesMade, 1);
    put(raw, 0x55, &e.currentRace, 1);
    put(raw, 0x56, e.attending.data(), kCrews);
    const int32_t tail[9] = {e.country,       e.make,      e.model,     e.carClass, e.partsPrizeOn,
                             e.prizeCategory, e.prizePart, e.timeOfDay, e.weather};
    put(raw, 0x60, tail, sizeof tail);
    w.bytes(raw.data(), raw.size());
}

// A car record: 242 bytes, 498 with its damage (docs/formats/saves.md,
// "Car records").
CarRecord readCar(core::ByteReader& r) {
    CarRecord c;
    readInto(r, c.name);
    c.base = r.u32();
    c.metallic = r.u32();
    c.metallicShine = r.f32();
    c.pearl = r.u32();
    c.pearlShine = r.f32();
    c.neonColour = r.u32();
    c.dialPanel = r.u32();
    c.dialText = r.u32();
    c.decalColour = r.u32();
    c.stickerColour = r.u32();
    c.rimColour = r.u32();
    c.rimColoured = r.u32();
    readInto(r, c.visual);
    readInto(r, c.parts);
    c.rideHeight = r.f32();
    c.gearSlider = r.f32();
    c.tintPercent = i16(r);
    for (auto& n : c.raceCounts) n = i16(r);
    c.invested = r.f32();
    c.won = r.f32();
    c.horn = r.u32();
    c.unknown50 = r.u32();
    c.unknown54 = r.u32();
    c.brakeWear = r.f32();
    c.unknown80 = r.u32();
    c.tyreWear = r.f32();
    c.unknown78 = r.u32();
    c.nitroTank = r.f32();
    c.bhp = r.f32();
    c.dynoTorque = r.f32();
    c.dynoPower = r.f32();
    c.dynoSpeed = r.f32();
    c.hasDamageGrid = r.u32() != 0;
    if (c.hasDamageGrid) readInto(r, c.damage);
    c.chip = r.f32();
    c.steeringDamaged = r.u32();
    c.turboBlown = r.u32();
    c.neonDamaged = r.u32();
    c.nitroLeak = r.u32();
    c.stickers = r.u32();
    return c;
}

void writeCar(Writer& w, const CarRecord& c) {
    w.bytes(c.name.data(), c.name.size());
    w.u32(c.base);
    w.u32(c.metallic);
    w.f32(c.metallicShine);
    w.u32(c.pearl);
    w.f32(c.pearlShine);
    w.u32(c.neonColour);
    w.u32(c.dialPanel);
    w.u32(c.dialText);
    w.u32(c.decalColour);
    w.u32(c.stickerColour);
    w.u32(c.rimColour);
    w.u32(c.rimColoured);
    w.bytes(c.visual.data(), kSlots);
    w.bytes(c.parts.data(), kSlots);
    w.f32(c.rideHeight);
    w.f32(c.gearSlider);
    w.u16(uint16_t(c.tintPercent));
    for (int16_t n : c.raceCounts) w.u16(uint16_t(n));
    w.f32(c.invested);
    w.f32(c.won);
    w.u32(c.horn);
    w.u32(c.unknown50);
    w.u32(c.unknown54);
    w.f32(c.brakeWear);
    w.u32(c.unknown80);
    w.f32(c.tyreWear);
    w.u32(c.unknown78);
    w.f32(c.nitroTank);
    w.f32(c.bhp);
    w.f32(c.dynoTorque);
    w.f32(c.dynoPower);
    w.f32(c.dynoSpeed);
    w.u32(c.hasDamageGrid ? 1 : 0);
    if (c.hasDamageGrid) w.bytes(c.damage.data(), c.damage.size());
    w.f32(c.chip);
    w.u32(c.steeringDamaged);
    w.u32(c.turboBlown);
    w.u32(c.neonDamaged);
    w.u32(c.nitroLeak);
    w.u32(c.stickers);
}

StockCar readStock(const std::array<uint8_t, 0x40>& raw) {
    const std::vector<uint8_t> bytes(raw.begin(), raw.end());
    core::ByteReader b(bytes, "stock car");
    StockCar s;
    s.slot = b.i32();
    s.car = b.i32();
    s.used = b.i32();
    s.condition = b.i32();
    s.drive = b.i32();
    s.mileage = b.i32();
    s.bhp = b.i32();
    s.price = b.i32();
    s.randomise = b.i32();
    s.damagePattern = b.i32();
    s.best = b.i32();
    s.base = b.u32();
    s.metallic = b.u32();
    s.pearl = b.u32();
    s.metallicShine = b.f32();
    s.pearlShine = b.f32();
    return s;
}

void writeStock(std::array<uint8_t, 0x40>& raw, const StockCar& s) {
    const int32_t ints[11] = {s.slot, s.car,   s.used,      s.condition,     s.drive, s.mileage,
                              s.bhp,  s.price, s.randomise, s.damagePattern, s.best};
    std::memcpy(raw.data(), ints, sizeof ints);
    const uint32_t colours[3] = {s.base, s.metallic, s.pearl};
    std::memcpy(raw.data() + 0x2c, colours, sizeof colours);
    std::memcpy(raw.data() + 0x38, &s.metallicShine, 4);
    std::memcpy(raw.data() + 0x3c, &s.pearlShine, 4);
}

void checkCount(const core::ByteReader& r, int32_t n, int32_t most, const char* what) {
    if (n < 0 || n > most) r.fail(std::string("bad ") + what + " count " + std::to_string(n));
}

} // namespace

CarRecord readCarRecord(core::ByteReader& r) {
    return readCar(r);
}

CareerState readCareerSave(const std::vector<uint8_t>& section) {
    core::ByteReader r(section, "CMSGlobal.sav");
    CareerState s;
    s.introDone = r.i32();

    // The clock and the events.
    s.clock.today.day = r.i32();
    s.clock.today.month = r.i32();
    s.clock.dayCount = r.i32();
    s.clock.monthCopy = r.i32();
    for (Event& e : s.events) e = readEvent(r);
    s.hostDateDay = r.i32();
    s.hostDateMonth = r.i32();

    // The player.
    PlayerState& p = s.player;
    p.money = r.i32();
    readInto(r, p.unusedPointers);
    p.mateCount = r.i32();
    checkCount(r, p.mateCount, kMates, "crew mate");
    for (int32_t& m : p.mates) m = r.i32();
    p.lastHostedMeet = r.i32();
    p.unknown624 = r.i32();
    p.betPrizes = r.i32();
    p.winnings = r.i32();
    p.racesJudged = i16(r);
    for (auto& v : p.winsByType) v = i16(r);
    for (auto& v : p.winsByLocation) v = i16(r);
    for (auto& v : p.crewBehind) v = i16(r);
    p.unknown4a = i16(r);
    p.racesLost = i16(r);
    readTable(r, p.partUnlocks);
    readTable(r, p.visualUnlocks);
    readTable(r, p.paintUnlock);
    readTable(r, p.unlockPlace);
    p.introPending = r.i32();
    p.completed = r.i32();
    p.carSpending = r.i32();
    p.carWinnings = r.i32();
    p.garageSellValue = r.i32();
    p.collectionCheck = r.i32();
    p.unknown4f8 = r.i32();
    p.bestCarCheck = r.i32();
    p.rivalSkill = r.f32();

    // The garage, then the filler cars (kept as read).
    const int32_t cars = r.i32();
    checkCount(r, cars, kGarageSize, "garage");
    for (int32_t i = 0; i < cars; ++i) s.garage.push_back(readCar(r));
    s.garageTail = r.u32();
    const size_t fillerStart = r.offset();
    const int32_t filler = r.i32();
    checkCount(r, filler, kGarageSize, "filler car");
    for (int32_t i = 0; i < filler; ++i) readCar(r);
    r.u32();
    s.fillerRaw.assign(section.begin() + long(fillerStart), section.begin() + long(r.offset()));

    // The phone.
    readInto(r, s.phone.contactsRaw);
    s.phone.contactCount = r.i32();
    s.phone.model = r.i32();
    s.phone.hostRightsExplained = r.i32();

    // The dealer.
    for (auto& raw : s.dealer.raw) readInto(r, raw);
    const int32_t stock = r.i32();
    checkCount(r, stock, kStockSlots, "stock car");
    for (int32_t i = 0; i < stock; ++i) s.dealer.stock.push_back(readStock(s.dealer.raw[size_t(i)]));
    s.dealer.topTier = r.i32();

    readInto(r, s.adviceRaw);

    s.history.next = r.i32();
    for (auto& series : s.history.series) {
        for (float& v : series) v = r.f32();
    }

    for (int i = 0; i < kCrews; ++i) {
        CrewState& c = s.crews[size_t(i)];
        for (float& v : c.pending) v = r.f32();
        c.respect = r.i32();
        for (int32_t& v : c.rights) v = r.i32();
        c.collectionReference = r.f32();
        c.bestCarReference = r.f32();
        c.showOffTarget = r.f32();
        if (i == 0) {
            for (auto& n : c.names) readInto(r, n);
            for (auto& n : c.shortNames) readInto(r, n);
        }
        c.hostOffered = r.i32();
        c.hostWon = r.i32();
        c.hostLost = r.i32();
        c.pinkSlipCounter = r.i32();
        for (int32_t& v : c.challengeWon) v = r.i32();
        c.contactDamage = r.i32();
        c.winsAtHost = r.i32();
        c.unknown2d4 = r.i32();
        c.unknown2d8 = r.i32();
        c.sideBetStake = r.f32();
        c.wonLastSideBet = r.i32();
        c.pinkSlips = r.i32();
    }

    for (MateState& m : s.mates) {
        m.joinCrew = r.i32();
        m.ability = r.f32();
        m.abilityLimit = r.f32();
        m.recover = r.f32();
        m.recoverLimit = r.f32();
        m.learnRate = r.f32();
        m.forgetRate = r.f32();
        m.joined = r.i32();
        m.races = r.i32();
        m.wins = r.i32();
        m.joinedMonth = r.i32();
        m.daysSinceRace = r.i32();
        m.joinCounter = r.i32();
        m.slot = r.i32();
    }
    return s;
}

std::vector<uint8_t> writeCareerSave(const CareerState& s) {
    Writer w;
    w.out.reserve(kCareerSaveSize);
    w.i32(s.introDone);
    w.i32(s.clock.today.day);
    w.i32(s.clock.today.month);
    w.i32(s.clock.dayCount);
    w.i32(s.clock.monthCopy);
    for (const Event& e : s.events) writeEvent(w, e);
    w.i32(s.hostDateDay);
    w.i32(s.hostDateMonth);

    const PlayerState& p = s.player;
    w.i32(p.money);
    w.bytes(p.unusedPointers.data(), p.unusedPointers.size());
    w.i32(p.mateCount);
    for (int32_t m : p.mates) w.i32(m);
    w.i32(p.lastHostedMeet);
    w.i32(p.unknown624);
    w.i32(p.betPrizes);
    w.i32(p.winnings);
    w.u16(uint16_t(p.racesJudged));
    for (auto v : p.winsByType) w.u16(uint16_t(v));
    for (auto v : p.winsByLocation) w.u16(uint16_t(v));
    for (auto v : p.crewBehind) w.u16(uint16_t(v));
    w.u16(uint16_t(p.unknown4a));
    w.u16(uint16_t(p.racesLost));
    for (int car = 0; car < kCarTable; ++car) w.bytes(p.partUnlocks.at(size_t(car)).data(), kSlots);
    for (int car = 0; car < kCarTable; ++car) w.bytes(p.visualUnlocks.at(size_t(car)).data(), kSlots);
    w.bytes(p.paintUnlock.data(), size_t(kCarTable));
    w.bytes(p.unlockPlace.data(), size_t(kCarTable));
    w.i32(p.introPending);
    w.i32(p.completed);
    w.i32(p.carSpending);
    w.i32(p.carWinnings);
    w.i32(p.garageSellValue);
    w.i32(p.collectionCheck);
    w.i32(p.unknown4f8);
    w.i32(p.bestCarCheck);
    w.f32(p.rivalSkill);

    w.i32(int32_t(s.garage.size()));
    for (const CarRecord& c : s.garage) writeCar(w, c);
    w.u32(s.garageTail);
    if (!s.fillerRaw.empty()) {
        w.bytes(s.fillerRaw.data(), s.fillerRaw.size());
    } else {
        // As the game fills it: stock celicas, each with an empty damage grid.
        const int32_t n = kGarageSize - int32_t(s.garage.size());
        w.i32(n);
        CarRecord filler;
        std::memcpy(filler.name.data(), "CELICA_STOCK", 12);
        filler.hasDamageGrid = true;
        for (int32_t i = 0; i < n; ++i) writeCar(w, filler);
        w.u32(0);
    }

    w.bytes(s.phone.contactsRaw.data(), s.phone.contactsRaw.size());
    w.i32(s.phone.contactCount);
    w.i32(s.phone.model);
    w.i32(s.phone.hostRightsExplained);

    auto raw = s.dealer.raw;
    for (size_t i = 0; i < s.dealer.stock.size() && i < raw.size(); ++i) writeStock(raw[i], s.dealer.stock[i]);
    for (const auto& r : raw) w.bytes(r.data(), r.size());
    w.i32(int32_t(s.dealer.stock.size()));
    w.i32(s.dealer.topTier);

    w.bytes(s.adviceRaw.data(), s.adviceRaw.size());
    w.i32(s.history.next);
    for (const auto& series : s.history.series) {
        for (float v : series) w.f32(v);
    }

    for (int i = 0; i < kCrews; ++i) {
        const CrewState& c = s.crews[size_t(i)];
        for (float v : c.pending) w.f32(v);
        w.i32(c.respect);
        for (int32_t v : c.rights) w.i32(v);
        w.f32(c.collectionReference);
        w.f32(c.bestCarReference);
        w.f32(c.showOffTarget);
        if (i == 0) {
            for (const auto& n : c.names) w.bytes(n.data(), n.size());
            for (const auto& n : c.shortNames) w.bytes(n.data(), n.size());
        }
        w.i32(c.hostOffered);
        w.i32(c.hostWon);
        w.i32(c.hostLost);
        w.i32(c.pinkSlipCounter);
        for (int32_t v : c.challengeWon) w.i32(v);
        w.i32(c.contactDamage);
        w.i32(c.winsAtHost);
        w.i32(c.unknown2d4);
        w.i32(c.unknown2d8);
        w.f32(c.sideBetStake);
        w.i32(c.wonLastSideBet);
        w.i32(c.pinkSlips);
    }

    for (const MateState& m : s.mates) {
        w.i32(m.joinCrew);
        w.f32(m.ability);
        w.f32(m.abilityLimit);
        w.f32(m.recover);
        w.f32(m.recoverLimit);
        w.f32(m.learnRate);
        w.f32(m.forgetRate);
        w.i32(m.joined);
        w.i32(m.races);
        w.i32(m.wins);
        w.i32(m.joinedMonth);
        w.i32(m.daysSinceRace);
        w.i32(m.joinCounter);
        w.i32(m.slot);
    }
    return std::move(w.out);
}

} // namespace game::career
