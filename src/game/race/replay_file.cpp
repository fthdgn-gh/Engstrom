#include "game/race/replay_file.h"

#include "core/byte_reader.h"
#include "game/career/career_save.h"

#include <algorithm>
#include <cmath>

namespace game {

namespace {

constexpr size_t kHeaderSize = 100;
constexpr size_t kBlockSize = 0x1efc;
constexpr size_t kBlockHeader = 12;
constexpr int kEntriesPerBlock = 240;
constexpr size_t kEntrySize = 33;
constexpr int kMaxBlocks = 48, kMaxCars = 6;
constexpr int kShowOff = 4;  // its cars' entries are each followed by a raw one (the move list)

ReplayKey unpack(const uint8_t* e, int& car) {
    const std::vector<uint8_t> bytes(e, e + kEntrySize);
    core::ByteReader r(bytes, "replay entry");
    ReplayKey k;
    k.time = r.f32();
    float q[4];
    for (float& v : q) v = float(r.u16()) / 32767.0f - 1.0f;
    k.qw = q[0], k.qx = q[1], k.qy = q[2], k.qz = q[3];  // stored w first
    k.position.x = r.f32();
    k.position.y = r.f32();
    k.position.z = r.f32();
    for (float& w : k.wheelSpin) w = float(r.u8()) * 1.5686f - 100.0f;
    k.rpm = float(r.u8()) * 10000.0f / 255.0f;
    // The throttle takes the whole byte, part bits and all, as the game
    // unpacks it.
    k.throttle = std::clamp(float(r.u8()) / 3.0f, 0.0f, 1.0f);
    const uint8_t steer = r.u8();
    k.steering = float(steer & 31) / 15.0f - 1.0f;
    car = steer >> 5;
    const uint8_t bits = r.u8();
    k.gear = bits & 15;
    k.nitro = (bits & 0x10) != 0;
    k.brake = (bits & 0x20) != 0;
    const uint8_t horn = r.u8();
    k.horn = (horn & 0x80) != 0;
    k.sound = float(horn & 0x7f) / 127.0f;
    return k;
}

float lerp(float a, float b, float w) {
    return a + (b - a) * w;
}

core::Vec3 catmullRom(core::Vec3 p0, core::Vec3 p1, core::Vec3 p2, core::Vec3 p3, float t) {
    const float t2 = t * t, t3 = t2 * t;
    return (p1 * 2.0f + (p2 - p0) * t + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * t2 +
            (p1 * 3.0f - p0 - p2 * 3.0f + p3) * t3) *
           0.5f;
}

} // namespace

ReplayFile readReplayFile(const std::vector<uint8_t>& hdr, const std::vector<uint8_t>& dat) {
    core::ByteReader r(hdr, "replay .hdr");
    ReplayFile f;
    const uint32_t endBlock = r.u32(), endIndex = r.u32();
    f.length = r.f32();
    const uint32_t datSize = r.u32();
    f.routeName = r.fixedString(32);
    f.route = r.fixedString(32);
    f.timeOfDay = int(r.u32());
    f.weather = int(r.u32());
    const int cars = r.u8();
    r.skip(1);  // the game mode it was recorded in
    f.raceType = r.u8();
    r.skip(1 + 4);  // 0, the car records' size
    f.laps = int(r.u32());
    if (cars < 1 || cars > kMaxCars) r.fail("bad car count " + std::to_string(cars));
    if (endBlock >= uint32_t(kMaxBlocks) || endIndex > uint32_t(kEntriesPerBlock))
        r.fail("bad end " + std::to_string(endBlock) + "/" + std::to_string(endIndex));
    for (int i = 0; i < cars; ++i) f.cars.push_back(career::readCarRecord(r));

    core::ByteReader d(dat, "replay .dat");
    if (datSize > dat.size() || dat.size() < kBlockSize) d.fail("shorter than its header says");
    const size_t blocks = std::min<size_t>(dat.size() / kBlockSize, size_t(kMaxBlocks));
    f.keys.assign(size_t(cars), {});
    // From block 0, entry 0, along the links to the end block's last entry.
    uint32_t block = 0;
    for (size_t visited = 0; visited <= blocks; ++visited) {
        if (block >= blocks) d.fail("block link out of range");
        const uint8_t* base = dat.data() + block * kBlockSize;
        const bool last = block == endBlock;
        const int count = last ? int(endIndex) : kEntriesPerBlock;
        for (int e = 0; e < count; ++e) {
            int car = 0;
            const ReplayKey k = unpack(base + kBlockHeader + size_t(e) * kEntrySize, car);
            if (car < cars) f.keys[size_t(car)].push_back(k);
            if (f.raceType == kShowOff) ++e;  // its raw entry
        }
        if (last) break;
        uint32_t next = 0;
        std::copy(base + 4, base + 8, reinterpret_cast<uint8_t*>(&next));
        block = next;
    }
    return f;
}

bool sampleReplay(const ReplayFile& replay, size_t car, float time, ReplayKey& out) {
    if (car >= replay.keys.size() || replay.keys[car].empty()) return false;
    const std::vector<ReplayKey>& keys = replay.keys[car];
    // The last key at or before `time`, and the next.
    const auto after =
        std::upper_bound(keys.begin(), keys.end(), time, [](float t, const ReplayKey& k) { return t < k.time; });
    if (after == keys.begin()) {
        out = keys.front();
        return true;
    }
    const size_t i1 = size_t(after - keys.begin()), i0 = i1 - 1;
    const ReplayKey& a = keys[i0];
    if (i1 >= keys.size() || keys[i1].time <= a.time) {
        out = a;
        return true;
    }
    const ReplayKey& b = keys[i1];
    const float w = (time - a.time) / (b.time - a.time);
    out = a;
    // Position: through the keys before and after the two, a straight line
    // where one is missing.
    if (i0 > 0 && i1 + 1 < keys.size()) {
        out.position = catmullRom(keys[i0 - 1].position, a.position, b.position, keys[i1 + 1].position, w);
    } else {
        out.position = a.position + (b.position - a.position) * w;
    }
    // Orientation: a spherical blend, the short way round.
    float bx = b.qx, by = b.qy, bz = b.qz, bw = b.qw;
    float d = a.qx * bx + a.qy * by + a.qz * bz + a.qw * bw;
    if (d < 0.0f) bx = -bx, by = -by, bz = -bz, bw = -bw, d = -d;
    float ka = 1.0f - w, kb = w;
    if (d < 0.9995f) {
        const float angle = std::acos(std::min(d, 1.0f)), s = std::sin(angle);
        ka = std::sin((1.0f - w) * angle) / s;
        kb = std::sin(w * angle) / s;
    }
    out.qx = ka * a.qx + kb * bx, out.qy = ka * a.qy + kb * by, out.qz = ka * a.qz + kb * bz;
    out.qw = ka * a.qw + kb * bw;
    const float n = std::sqrt(out.qx * out.qx + out.qy * out.qy + out.qz * out.qz + out.qw * out.qw);
    if (n > 0.0f) out.qx /= n, out.qy /= n, out.qz /= n, out.qw /= n;
    for (size_t wheel = 0; wheel < 4; ++wheel) {
        const float spin = lerp(a.wheelSpin[wheel], b.wheelSpin[wheel], w);
        out.wheelSpin[wheel] = spin > -5.0f && spin < 5.0f ? 0.0f : spin;
    }
    out.steering = lerp(a.steering, b.steering, w);
    out.rpm = lerp(a.rpm, b.rpm, w);
    out.throttle = lerp(a.throttle, b.throttle, w);
    out.sound = lerp(a.sound, b.sound, w);
    const ReplayKey& nearer = w < 0.5f ? a : b;
    out.nitro = nearer.nitro;
    out.brake = nearer.brake;
    out.gear = nearer.gear;
    out.time = time;
    return true;
}

} // namespace game
