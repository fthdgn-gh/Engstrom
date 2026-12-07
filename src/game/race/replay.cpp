#include "game/race/replay.h"

#include "core/compress.h"
#include "game/race/race_session.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>

namespace game {

namespace {

constexpr char kMagic[4] = {'J', 'R', 'P', 'L'};
constexpr size_t kStepBytes = 8;

void put32(std::vector<uint8_t>& out, uint32_t v) {
    for (int i = 0; i < 4; ++i) out.push_back(uint8_t(v >> (8 * i)));
}
uint32_t get32(const uint8_t* p) {
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}

void putStep(std::vector<uint8_t>& out, const ReplayStep& s) {
    out.push_back(uint8_t(s.throttle));
    out.push_back(uint8_t(s.throttle >> 8));
    out.push_back(uint8_t(s.brake));
    out.push_back(uint8_t(s.brake >> 8));
    const uint16_t steering = uint16_t(s.steering);
    out.push_back(uint8_t(steering));
    out.push_back(uint8_t(steering >> 8));
    out.push_back(uint8_t(s.gear));
    out.push_back(s.flags);
}
ReplayStep getStep(const uint8_t* p) {
    ReplayStep s;
    s.throttle = uint16_t(p[0] | p[1] << 8);
    s.brake = uint16_t(p[2] | p[3] << 8);
    s.steering = int16_t(uint16_t(p[4] | p[5] << 8));
    s.gear = int8_t(p[6]);
    s.flags = p[7];
    return s;
}

uint16_t unit(float v) {
    return uint16_t(std::lround(std::clamp(v, 0.0f, 1.0f) * 65535.0f));
}

} // namespace

ReplayStep ReplayStep::from(const physics::VehicleControls& c) {
    ReplayStep s;
    s.throttle = unit(c.throttle);
    s.brake = unit(c.brake);
    s.steering = int16_t(std::lround(std::clamp(c.steering, -1.0f, 1.0f) * 32767.0f));
    if (c.handbrake > 0.5f) s.flags |= kHandbrake;
    if (c.nitro) s.flags |= kNitro;
    return s;
}

physics::VehicleControls ReplayStep::controls() const {
    physics::VehicleControls c;
    c.throttle = float(throttle) / 65535.0f;
    c.brake = float(brake) / 65535.0f;
    c.steering = float(steering) / 32767.0f;
    c.handbrake = (flags & kHandbrake) ? 1.0f : 0.0f;
    c.nitro = (flags & kNitro) != 0;
    return c;
}

bool ReplayStep::operator==(const ReplayStep& o) const {
    return throttle == o.throttle && brake == o.brake && steering == o.steering && gear == o.gear && flags == o.flags;
}

float Replay::seconds() const {
    return float(steps.size()) * RaceSession::kStep;
}

bool Replay::save(const std::string& path) const {
    // Runs of equal steps: a count, then the step; player 1's, then
    // player 2's.
    std::vector<uint8_t> body;
    for (const std::vector<ReplayStep>* list : {&steps, &secondSteps}) {
        for (size_t i = 0; i < list->size();) {
            size_t n = 1;
            while (i + n < list->size() && (*list)[i + n] == (*list)[i] && n < 0xFFFFFFFFu) ++n;
            put32(body, uint32_t(n));
            putStep(body, (*list)[i]);
            i += n;
        }
    }
    std::vector<uint8_t> file(kMagic, kMagic + 4);
    put32(file, kVersion);
    put32(file, uint32_t(race));
    put32(file, uint32_t(steps.size()));
    put32(file, uint32_t(body.size()));
    uint32_t hold;
    std::memcpy(&hold, &startHold, 4);
    put32(file, hold);
    put32(file, (autopilot ? 1u : 0u) | uint32_t(heat & 3) << 1);
    put32(file, uint32_t(secondSteps.size()));
    const std::vector<uint8_t> packed = core::deflate(body);
    file.insert(file.end(), packed.begin(), packed.end());
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(file.data()), std::streamsize(file.size()));
    return bool(out);
}

std::optional<Replay> Replay::load(const std::string& path, std::string* error) {
    const auto fail = [&](const std::string& what) -> std::optional<Replay> {
        if (error) *error = path + ": " + what;
        return std::nullopt;
    };
    std::ifstream in(path, std::ios::binary);
    if (!in) return fail("cannot open");
    const std::vector<uint8_t> file{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    if (file.size() < 20 || std::memcmp(file.data(), kMagic, 4) != 0) return fail("not a replay");
    const uint32_t version = get32(&file[4]);
    if (version < 1 || version > kVersion) return fail("replay version " + std::to_string(version));
    const size_t header = version == 1 ? 20 : version == 2 ? 24 : version == 3 ? 28 : 32;
    if (file.size() < header) return fail("not a replay");
    Replay r;
    r.race = int(get32(&file[8]));
    const uint32_t count = get32(&file[12]);
    const uint32_t bodySize = get32(&file[16]);
    if (version >= 2) {
        const uint32_t hold = get32(&file[20]);
        std::memcpy(&r.startHold, &hold, 4);
    }
    if (version >= 3) {
        const uint32_t flags = get32(&file[24]);
        r.autopilot = (flags & 1u) != 0;
        r.heat = int(flags >> 1 & 3u);
    }
    const uint32_t secondCount = version >= 4 ? get32(&file[28]) : 0;
    const auto body = core::inflate(std::vector<uint8_t>(file.begin() + ptrdiff_t(header), file.end()), bodySize);
    if (!body) return fail("damaged");
    size_t p = 0;
    for (auto [list, total] : {std::pair{&r.steps, count}, std::pair{&r.secondSteps, secondCount}}) {
        for (; list->size() < total && p + 4 + kStepBytes <= body->size(); p += 4 + kStepBytes) {
            const uint32_t n = get32(&(*body)[p]);
            const ReplayStep s = getStep(&(*body)[p + 4]);
            if (list->size() + n > total) return fail("more steps than its header says");
            list->insert(list->end(), n, s);
        }
        if (list->size() != total) return fail("fewer steps than its header says");
    }
    return r;
}

} // namespace game
