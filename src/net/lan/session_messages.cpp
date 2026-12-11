#include "net/lan/session_messages.h"

// docs/formats/network.md, "The session": every layout below is a table there.

#include <algorithm>
#include <cmath>
#include <cstring>

namespace net::lan {

namespace {

constexpr size_t kCarBlockSize = 0x74;

void putU32(std::vector<uint8_t>& o, size_t at, uint32_t v) {
    for (int i = 0; i < 4; ++i) o[at + size_t(i)] = uint8_t(v >> (8 * i));
}
uint32_t getU32(const uint8_t* p) {
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}
void putF32(std::vector<uint8_t>& o, size_t at, float f) {
    uint32_t v;
    std::memcpy(&v, &f, 4);
    putU32(o, at, v);
}
float getF32(const uint8_t* p) {
    const uint32_t v = getU32(p);
    float f;
    std::memcpy(&f, &v, 4);
    return f;
}
void putS16(std::vector<uint8_t>& o, size_t at, float value, float scale) {
    const long q = std::lround(std::clamp(value * scale, -32768.0f, 32767.0f));
    const auto v = uint16_t(int16_t(q));
    o[at] = uint8_t(v);
    o[at + 1] = uint8_t(v >> 8);
}
float getS16(const uint8_t* p, float scale) {
    return float(int16_t(uint16_t(p[0] | p[1] << 8))) / scale;
}
uint8_t quantise(float value, float scale, float lo, float hi) {
    return uint8_t(int8_t(std::lround(std::clamp(value * scale, lo, hi))));
}

// A text field of `size` bytes: at most size - 1 characters and a 0.
void putText(std::vector<uint8_t>& o, size_t at, const std::string& s, size_t size) {
    const size_t n = std::min(s.size(), size - 1);
    std::copy(s.begin(), s.begin() + long(n), o.begin() + long(at));
    o[at + n] = 0;
}
// Up to the first 0 or `size` bytes, whichever comes first (the game's
// senders do not always end a field).
std::string getText(const uint8_t* p, size_t size) {
    size_t n = 0;
    while (n < size && p[n]) ++n;
    return std::string(reinterpret_cast<const char*>(p), n);
}

void putSettings(std::vector<uint8_t>& o, const RaceSettings& s, size_t district, size_t route, size_t values) {
    putText(o, district, s.district, 32);
    putText(o, route, s.route, 32);
    putU32(o, values, uint32_t(s.laps));
    putU32(o, values + 4, uint32_t(s.timeOfDay));
    putU32(o, values + 8, uint32_t(s.weather));
    putU32(o, values + 12, uint32_t(s.carGroup));
    putU32(o, values + 16, uint32_t(s.timeLimit));
}
RaceSettings getSettings(const uint8_t* m, size_t district, size_t route, size_t values) {
    RaceSettings s;
    s.district = getText(m + district, 32);
    s.route = getText(m + route, 32);
    s.laps = int32_t(getU32(m + values));
    s.timeOfDay = int32_t(getU32(m + values + 4));
    s.weather = int32_t(getU32(m + values + 8));
    s.carGroup = int32_t(getU32(m + values + 12));
    s.timeLimit = int32_t(getU32(m + values + 16));
    return s;
}

bool is(const std::vector<uint8_t>& m, uint8_t id, size_t size) {
    return m.size() >= size && m[0] == id;
}

} // namespace

// --- The small ones --------------------------------------------------------

std::vector<uint8_t> withValue(uint8_t id, uint32_t value) {
    std::vector<uint8_t> o(8, 0);
    o[0] = id;
    putU32(o, 4, value);
    return o;
}

std::vector<uint8_t> withPair(uint8_t id, uint32_t first, uint32_t second) {
    std::vector<uint8_t> o(12, 0);
    o[0] = id;
    putU32(o, 4, first);
    putU32(o, 8, second);
    return o;
}

std::vector<uint8_t> withKey(uint8_t id, const std::string& key) {
    std::vector<uint8_t> o(0x21, 0);
    o[0] = id;
    putText(o, 1, key, 32);
    return o;
}

std::optional<uint32_t> readValue(const std::vector<uint8_t>& m) {
    if (m.size() < 8) return std::nullopt;
    return getU32(&m[4]);
}

std::optional<std::pair<uint32_t, uint32_t>> readPair(const std::vector<uint8_t>& m) {
    if (m.size() < 12) return std::nullopt;
    return std::make_pair(getU32(&m[4]), getU32(&m[8]));
}

std::optional<std::string> readKey(const std::vector<uint8_t>& m) {
    if (m.size() < 0x21) return std::nullopt;
    return getText(&m[1], 32);
}

// --- The car block ---------------------------------------------------------

void putCarBlock(std::vector<uint8_t>& o, size_t at, const CarBlock& c) {
    putText(o, at, c.carId, 24);
    std::copy(c.visual.begin(), c.visual.end(), o.begin() + long(at + 0x18));
    std::copy(c.performance.begin(), c.performance.end(), o.begin() + long(at + 0x22));
    putU32(o, at + 0x2c, c.neon);
    putU32(o, at + 0x30, c.paintBase);
    putU32(o, at + 0x34, c.paintMetallic);
    putU32(o, at + 0x38, c.paintPearl);
    putU32(o, at + 0x3c, c.decal);
    putU32(o, at + 0x40, c.stickers);
    putU32(o, at + 0x44, c.stickersOn);
    putF32(o, at + 0x48, c.metallicShine);
    putF32(o, at + 0x4c, c.pearlShine);
    putU32(o, at + 0x50, c.dial1);
    putU32(o, at + 0x54, c.dial2);
    putU32(o, at + 0x58, c.rim);
    putU32(o, at + 0x5c, c.rimChosen);
    putF32(o, at + 0x60, c.tint);
    putF32(o, at + 0x64, c.rideHeight);
    putF32(o, at + 0x68, c.gears);
    putF32(o, at + 0x6c, c.chip);
    putU32(o, at + 0x70, c.horn);
}

CarBlock getCarBlock(const uint8_t* p) {
    CarBlock c;
    c.carId = getText(p, 24);
    std::copy(p + 0x18, p + 0x22, c.visual.begin());
    std::copy(p + 0x22, p + 0x2c, c.performance.begin());
    c.neon = getU32(p + 0x2c);
    c.paintBase = getU32(p + 0x30);
    c.paintMetallic = getU32(p + 0x34);
    c.paintPearl = getU32(p + 0x38);
    c.decal = getU32(p + 0x3c);
    c.stickers = getU32(p + 0x40);
    c.stickersOn = getU32(p + 0x44);
    c.metallicShine = getF32(p + 0x48);
    c.pearlShine = getF32(p + 0x4c);
    c.dial1 = getU32(p + 0x50);
    c.dial2 = getU32(p + 0x54);
    c.rim = getU32(p + 0x58);
    c.rimChosen = getU32(p + 0x5c);
    c.tint = getF32(p + 0x60);
    c.rideHeight = getF32(p + 0x64);
    c.gears = getF32(p + 0x68);
    c.chip = getF32(p + 0x6c);
    c.horn = getU32(p + 0x70);
    return c;
}

std::vector<uint8_t> car(uint32_t index, const CarBlock& c) {
    std::vector<uint8_t> o(0x7c, 0);
    o[0] = msg::kCar;
    putU32(o, 4, index);
    putCarBlock(o, 8, c);
    return o;
}

std::optional<std::pair<uint32_t, CarBlock>> readCar(const std::vector<uint8_t>& m) {
    if (!is(m, msg::kCar, 0x7c)) return std::nullopt;
    return std::make_pair(getU32(&m[4]), getCarBlock(&m[8]));
}

std::vector<uint8_t> carChoice(uint32_t index, bool ready, const CarBlock& c) {
    std::vector<uint8_t> o(0x80, 0);
    o[0] = msg::kCarChoice;
    putU32(o, 4, index);
    putU32(o, 8, ready ? 1 : 0);
    putCarBlock(o, 0xc, c);
    return o;
}

std::optional<CarChoice> readCarChoice(const std::vector<uint8_t>& m) {
    if (!is(m, msg::kCarChoice, 0x80)) return std::nullopt;
    CarChoice c;
    c.index = getU32(&m[4]);
    c.ready = getU32(&m[8]) != 0;
    c.car = getCarBlock(&m[0xc]);
    return c;
}

// --- Player info -----------------------------------------------------------

std::vector<uint8_t> playerInfo(const PlayerInfo& p) {
    std::vector<uint8_t> o(0xdc, 0);
    o[0] = msg::kPlayerInfo;
    putU32(o, 4, p.index);
    putText(o, 8, p.name.substr(0, kMostNameChars), 28);
    const PlayerValues& v = p.values;
    const uint32_t at = 0x24;
    putU32(o, at, v.notRacing);
    putU32(o, at + 4, v.ready);
    putU32(o, at + 8, uint32_t(v.gridSlot));
    putU32(o, at + 12, uint32_t(v.raceDistance));
    putU32(o, at + 16, v.finished);
    putF32(o, at + 20, v.raceTime);
    putF32(o, at + 24, v.bestLap);
    putU32(o, at + 28, uint32_t(v.place));
    putU32(o, at + 32, v.gone);
    putU32(o, at + 36, uint32_t(v.points));
    putU32(o, at + 40, uint32_t(v.races));
    putU32(o, at + 44, uint32_t(v.showOffScore));
    putU32(o, at + 48, v.timedOut);
    // Online: +0x58 = 1 and the account's record from +0x5c, its profile id 4
    // bytes in (the rest of the record is not sent: docs/formats/network.md).
    if (p.profile != 0) {
        putU32(o, 0x58, 1);
        putU32(o, 0x5c + 4, p.profile);
    }
    return o;
}

std::optional<PlayerInfo> readPlayerInfo(const std::vector<uint8_t>& m) {
    if (!is(m, msg::kPlayerInfo, 0xdc)) return std::nullopt;
    PlayerInfo p;
    p.index = getU32(&m[4]);
    p.name = getText(&m[8], kMostNameChars);
    const uint8_t* v = &m[0x24];
    p.values.notRacing = getU32(v);
    p.values.ready = getU32(v + 4);
    p.values.gridSlot = int32_t(getU32(v + 8));
    p.values.raceDistance = int32_t(getU32(v + 12));
    p.values.finished = getU32(v + 16);
    p.values.raceTime = getF32(v + 20);
    p.values.bestLap = getF32(v + 24);
    p.values.place = int32_t(getU32(v + 28));
    p.values.gone = getU32(v + 32);
    p.values.points = int32_t(getU32(v + 36));
    p.values.races = int32_t(getU32(v + 40));
    p.values.showOffScore = int32_t(getU32(v + 44));
    p.values.timedOut = getU32(v + 48);
    if (getU32(&m[0x58]) != 0) p.profile = getU32(&m[0x5c + 4]);
    return p;
}

// --- The session state and the roster --------------------------------------

std::vector<uint8_t> sessionState(const SessionState& s) {
    std::vector<uint8_t> o(0x60, 0);
    o[0] = msg::kSessionState;
    putU32(o, 4, uint32_t(s.stage));
    putU32(o, 8, s.sequence);
    putSettings(o, s.settings, 0xc, 0x2c, 0x4c);
    return o;
}

std::optional<SessionState> readSessionState(const std::vector<uint8_t>& m) {
    if (!is(m, msg::kSessionState, 0x60)) return std::nullopt;
    SessionState s;
    s.stage = int32_t(getU32(&m[4]));
    s.sequence = getU32(&m[8]);
    s.settings = getSettings(m.data(), 0xc, 0x2c, 0x4c);
    return s;
}

std::vector<uint8_t> roster(const Roster& r) {
    std::vector<uint8_t> o(0x444, 0);
    o[0] = msg::kRoster;
    putSettings(o, r.settings, 1, 0x21, 0x44);
    putU32(o, 0x58, r.watchOnly ? 1 : 0);
    const size_t n = std::min(r.players.size(), size_t(kRosterSlots));
    putU32(o, 0x5c, uint32_t(n));
    for (size_t k = 0; k < n; ++k) {
        const RosterPlayer& p = r.players[k];
        putU32(o, 0x60 + 4 * k, uint32_t(p.machine));
        putU32(o, 0x78 + 4 * k, p.index);
        // 26 bytes, so 25 characters and an end the game's reader can rely on.
        putText(o, 0x90 + 26 * k, p.name, 26);
        putCarBlock(o, 0x12c + kCarBlockSize * k, p.car);
        putU32(o, 0x3e4 + 4 * k, p.gone);
        putF32(o, 0x3fc + 4 * k, p.raceTime);
        putF32(o, 0x414 + 4 * k, p.bestLap);
        putU32(o, 0x42c + 4 * k, uint32_t(p.gridSlot));
    }
    return o;
}

std::optional<Roster> readRoster(const std::vector<uint8_t>& m) {
    if (!is(m, msg::kRoster, 0x444)) return std::nullopt;
    Roster r;
    r.settings = getSettings(m.data(), 1, 0x21, 0x44);
    r.watchOnly = getU32(&m[0x58]) != 0;
    const size_t n = std::min<size_t>(getU32(&m[0x5c]), kRosterSlots);
    for (size_t k = 0; k < n; ++k) {
        RosterPlayer p;
        p.machine = int32_t(getU32(&m[0x60 + 4 * k]));
        p.index = getU32(&m[0x78 + 4 * k]);
        p.name = getText(&m[0x90 + 26 * k], 26);
        p.car = getCarBlock(&m[0x12c + kCarBlockSize * k]);
        p.gone = getU32(&m[0x3e4 + 4 * k]);
        p.raceTime = getF32(&m[0x3fc + 4 * k]);
        p.bestLap = getF32(&m[0x414 + 4 * k]);
        p.gridSlot = int32_t(getU32(&m[0x42c + 4 * k]));
        r.players.push_back(std::move(p));
    }
    return r;
}

// --- The race --------------------------------------------------------------

namespace {
constexpr float kVelocity = 242.72223f, kAngular = 3276.75f, kWheel = 131.07f, kEngine = 41.72087f;
}

std::vector<uint8_t> carState(const CarStateMessage& m) {
    std::vector<uint8_t> o(0x4c, 0);
    o[0] = msg::kCarState;
    putU32(o, 4, m.index);
    putF32(o, 8, m.clock);
    const size_t s = 0xc;
    const CarState& c = m.state;
    for (size_t i = 0; i < 3; ++i) putF32(o, s + 4 * i, c.position[i]);
    for (size_t i = 0; i < 3; ++i) putS16(o, s + 0xc + 2 * i, c.velocity[i], kVelocity);
    for (size_t i = 0; i < 4; ++i) putF32(o, s + 0x14 + 4 * i, c.orientation[i]);
    for (size_t i = 0; i < 3; ++i) putS16(o, s + 0x24 + 2 * i, c.angularVelocity[i], kAngular);
    for (size_t i = 0; i < 4; ++i) putS16(o, s + 0x2a + 2 * i, c.wheelSpin[i], kWheel);
    o[s + 0x32] = quantise(c.throttle, 127, -127, 127);
    o[s + 0x33] = uint8_t(std::lround(std::clamp(c.brake * 255.0f, 0.0f, 255.0f)));
    o[s + 0x34] = uint8_t(std::lround(std::clamp(c.handbrake * 255.0f, 0.0f, 255.0f)));
    o[s + 0x35] = quantise(c.steering, 127, -127, 127);
    putS16(o, s + 0x36, c.engine, kEngine);
    putF32(o, s + 0x38, c.raceDistance);
    o[s + 0x3d] = uint8_t((c.gear & 7) | (c.clutch ? 0x08 : 0) | (c.putBack ? 0x10 : 0) | (c.paused ? 0x20 : 0) |
                          (c.horn ? 0x40 : 0) | (c.nitro ? 0x80 : 0));
    return o;
}

std::optional<CarStateMessage> readCarState(const std::vector<uint8_t>& m) {
    if (!is(m, msg::kCarState, 0x4c)) return std::nullopt;
    CarStateMessage out;
    out.index = getU32(&m[4]);
    out.clock = getF32(&m[8]);
    const uint8_t* s = &m[0xc];
    CarState& c = out.state;
    for (size_t i = 0; i < 3; ++i) c.position[i] = getF32(s + 4 * i);
    for (size_t i = 0; i < 3; ++i) c.velocity[i] = getS16(s + 0xc + 2 * i, kVelocity);
    for (size_t i = 0; i < 4; ++i) c.orientation[i] = getF32(s + 0x14 + 4 * i);
    for (size_t i = 0; i < 3; ++i) c.angularVelocity[i] = getS16(s + 0x24 + 2 * i, kAngular);
    for (size_t i = 0; i < 4; ++i) c.wheelSpin[i] = getS16(s + 0x2a + 2 * i, kWheel);
    c.throttle = float(int8_t(s[0x32])) / 127.0f;
    c.brake = float(s[0x33]) / 255.0f;
    c.handbrake = float(s[0x34]) / 255.0f;
    c.steering = std::clamp(float(int8_t(s[0x35])) / 127.0f, -1.0f, 1.0f);
    c.engine = getS16(s + 0x36, kEngine);
    c.raceDistance = getF32(s + 0x38);
    const uint8_t bits = s[0x3d];
    c.gear = bits & 7;
    c.clutch = bits & 0x08;
    c.putBack = bits & 0x10;
    c.paused = bits & 0x20;
    c.horn = bits & 0x40;
    c.nitro = bits & 0x80;
    return out;
}

std::vector<uint8_t> finished(const Finished& f) {
    std::vector<uint8_t> o(0x10, 0);
    o[0] = msg::kFinished;
    putU32(o, 4, f.index);
    putF32(o, 8, f.raceTime);
    putF32(o, 0xc, f.bestLap);
    return o;
}

std::optional<Finished> readFinished(const std::vector<uint8_t>& m) {
    if (!is(m, msg::kFinished, 0x10)) return std::nullopt;
    return Finished{getU32(&m[4]), getF32(&m[8]), getF32(&m[0xc])};
}

std::vector<uint8_t> clockRequest(float askerClock) {
    std::vector<uint8_t> o(8, 0);
    o[0] = msg::kClockRequest;
    putF32(o, 4, askerClock);
    return o;
}

std::vector<uint8_t> clockAnswer(float askerClock, float hostClock) {
    std::vector<uint8_t> o(0xc, 0);
    o[0] = msg::kClockAnswer;
    putF32(o, 4, askerClock);
    putF32(o, 8, hostClock);
    return o;
}

std::optional<float> readClockRequest(const std::vector<uint8_t>& m) {
    if (!is(m, msg::kClockRequest, 8)) return std::nullopt;
    return getF32(&m[4]);
}

std::optional<std::pair<float, float>> readClockAnswer(const std::vector<uint8_t>& m) {
    if (!is(m, msg::kClockAnswer, 0xc)) return std::nullopt;
    return std::make_pair(getF32(&m[4]), getF32(&m[8]));
}

} // namespace net::lan
