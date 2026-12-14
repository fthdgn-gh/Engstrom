#include "game/race/drive_trace.h"

#include "game/race/replay_file.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace game {

namespace {

constexpr const char* kMagic = "engstrom-drive-trace";
constexpr int kVersion = 1;

struct Q {
    float w = 1, x = 0, y = 0, z = 0;
};

Q quat(const std::array<float, 4>& o) {  // stored x, y, z, w
    return {o[3], o[0], o[1], o[2]};
}

Q mul(const Q& a, const Q& b) {
    return {a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z, a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
            a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w};
}

Q conj(const Q& q) {
    return {q.w, -q.x, -q.y, -q.z};
}

// v in the car's frame from world: the inverse of the body's rotation
// (the physics' q' = 1/2 (0, omega) q, omega in world axes).
core::Vec3 toLocal(const Q& q, core::Vec3 v) {
    const Q r = mul(mul(conj(q), Q{0, v.x, v.y, v.z}), q);
    return {r.x, r.y, r.z};
}

// A world angular velocity turning `from` into `to` over `seconds`.
core::Vec3 turnRate(const Q& from, const Q& to, float seconds) {
    Q d = mul(to, conj(from));
    if (d.w < 0) d = {-d.w, -d.x, -d.y, -d.z};  // the short way
    const float s = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
    if (s < 1e-9f || seconds <= 0) return {};
    const float angle = 2.0f * std::atan2(s, d.w);
    const float k = angle / (s * seconds);
    return {d.x * k, d.y * k, d.z * k};
}

bool readFloat(std::istringstream& in, float& out, bool& missing) {
    std::string t;
    if (!(in >> t)) return false;
    missing = t == "-";
    out = missing ? 0.0f : std::strtof(t.c_str(), nullptr);
    return true;
}

} // namespace

std::optional<DriveTrace> parseDriveTrace(const std::string& text, std::string* error) {
    const auto fail = [&](const std::string& why) -> std::optional<DriveTrace> {
        if (error) *error = why;
        return std::nullopt;
    };
    std::istringstream in(text);
    std::string line;
    if (!std::getline(in, line)) return fail("empty");
    {
        std::istringstream l(line);
        std::string magic;
        int version = 0;
        l >> magic >> version;
        if (magic != kMagic) return fail("not a drive trace");
        if (version != kVersion) return fail("drive trace version " + std::to_string(version));
    }
    DriveTrace t;
    int number = 1;
    while (std::getline(in, line)) {
        ++number;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        std::istringstream l(line);
        std::string key;
        l >> key;
        if (key == "s") {
            TraceSample s;
            float v[28];
            bool missing[28] = {};
            int n = 0;
            while (n < 28 && readFloat(l, v[n], missing[n])) ++n;
            if (n != 28) return fail("line " + std::to_string(number) + ": a sample needs 28 numbers");
            s.time = v[0];
            s.centre = {v[1], v[2], v[3]};
            s.orientation = {v[4], v[5], v[6], v[7]};
            s.hasVelocity = !missing[8];
            s.localVelocity = {v[8], v[9], v[10]};
            s.localAngularVelocity = {v[11], v[12], v[13]};
            s.wheelSpin = {v[14], v[15], v[16], v[17]};
            s.rpm = v[18];
            s.gear = int(v[19]);
            s.clutch = missing[20] ? -1.0f : v[20];
            s.controls.throttle = v[21];
            s.controls.brake = v[22];
            s.controls.handbrake = v[23];
            s.controls.steering = v[24];
            s.controls.nitro = v[25] != 0.0f;
            s.brakeMu = missing[26] ? -1.0f : v[26];
            s.tyreLateralMu = missing[27] ? -1.0f : v[27];
            if (!t.samples.empty() && s.time <= t.samples.back().time) {
                return fail("line " + std::to_string(number) + ": time goes back");
            }
            t.samples.push_back(s);
            continue;
        }
        std::string value;
        std::getline(l >> std::ws, value);
        if (key == "source") {
            t.source = value;
        } else if (key == "route") {
            t.route = value;
        } else if (key == "car") {
            t.car = value;
        } else if (key == "driver") {
            t.player = value != "opponent";
        } else if (key == "weather") {
            t.wet = value == "wet";
        } else if (key == "controls") {
            t.blendControls = value == "blended";
        } else if (key == "race") {
            t.race = std::atoi(value.c_str());
        } else if (key == "parts") {
            t.partsGiven = true;
            std::istringstream p(value);
            FittedParts& f = t.parts;
            for (int& slot : f.slot) p >> slot;
            int spoiler = 0, bumper = 0;
            p >> f.gearSlider >> f.chip >> f.nitroTank >> f.tyreWear >> f.brakeWear >> f.horn >> f.gearbox >> spoiler >>
                bumper;
            if (!p)
                return fail("line " + std::to_string(number) + ": parts needs " + std::to_string(f.slot.size() + 9) +
                            " numbers");
            f.customSpoiler = spoiler != 0;
            f.customFrontBumper = bumper != 0;
        }  // other keys: for whoever wrote it
    }
    if (t.car.empty() || t.route.empty()) return fail("no car or route");
    if (t.samples.size() < 2) return fail("fewer than two samples");
    return t;
}

std::string formatDriveTrace(const DriveTrace& t) {
    std::ostringstream out;
    out << kMagic << ' ' << kVersion << '\n';
    out << "source " << t.source << '\n';
    out << "route " << t.route << '\n';
    out << "car " << t.car << '\n';
    out << "driver " << (t.player ? "player" : "opponent") << '\n';
    out << "weather " << (t.wet ? "wet" : "dry") << '\n';
    out << "controls " << (t.blendControls ? "blended" : "held") << '\n';
    if (t.race > 0) out << "race " << t.race << '\n';
    out << "# parts: each category's slot (-1 stock), gear slider, chip, nitro tank, tyre and brake wear, horn,"
           " gearbox, custom spoiler, custom front bumper\n";
    out << "parts";
    for (const int slot : t.parts.slot) out << ' ' << slot;
    out << ' ' << t.parts.gearSlider << ' ' << t.parts.chip << ' ' << t.parts.nitroTank << ' ' << t.parts.tyreWear
        << ' ' << t.parts.brakeWear << ' ' << t.parts.horn << ' ' << t.parts.gearbox << ' '
        << (t.parts.customSpoiler ? 1 : 0) << ' ' << (t.parts.customFrontBumper ? 1 : 0) << '\n';
    out << "# s time  centre x y z (m)  orientation x y z w  velocity x y z (m/s, car frame)"
           "  turning x y z (rad/s, car frame)  wheels 0-3 (rad/s)  rpm gear clutch"
           "  throttle brake handbrake steering nitro  brake mu, tyre lateral mu (- the car's own)\n";
    char buf[512];
    for (const TraceSample& s : t.samples) {
        std::snprintf(buf, sizeof buf, "s %.6f  %.4f %.4f %.4f  %.6f %.6f %.6f %.6f", s.time, s.centre.x, s.centre.y,
                      s.centre.z, s.orientation[0], s.orientation[1], s.orientation[2], s.orientation[3]);
        out << buf;
        if (s.hasVelocity) {
            std::snprintf(buf, sizeof buf, "  %.4f %.4f %.4f  %.5f %.5f %.5f", s.localVelocity.x, s.localVelocity.y,
                          s.localVelocity.z, s.localAngularVelocity.x, s.localAngularVelocity.y,
                          s.localAngularVelocity.z);
            out << buf;
        } else {
            out << "  - - -  - - -";
        }
        std::snprintf(buf, sizeof buf, "  %.3f %.3f %.3f %.3f  %.1f %d", s.wheelSpin[0], s.wheelSpin[1], s.wheelSpin[2],
                      s.wheelSpin[3], s.rpm, s.gear);
        out << buf;
        if (s.clutch < 0) {
            out << " -";
        } else {
            std::snprintf(buf, sizeof buf, " %.3f", s.clutch);
            out << buf;
        }
        std::snprintf(buf, sizeof buf, "  %.4f %.4f %.0f %.4f %d", s.controls.throttle, s.controls.brake,
                      s.controls.handbrake, s.controls.steering, s.controls.nitro ? 1 : 0);
        out << buf;
        for (const float mu : {s.brakeMu, s.tyreLateralMu}) {
            if (mu < 0) {
                out << " -";
            } else {
                std::snprintf(buf, sizeof buf, " %.4f", mu);
                out << buf;
            }
        }
        out << '\n';
    }
    return out.str();
}

void fillVelocities(DriveTrace& trace) {
    std::vector<TraceSample>& s = trace.samples;
    if (s.size() < 2) return;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i].hasVelocity) continue;
        const size_t a = i == 0 ? 0 : i - 1, b = std::min(i + 1, s.size() - 1);
        const float dt = s[b].time - s[a].time;
        if (dt <= 0) continue;
        const core::Vec3 world = (s[b].centre - s[a].centre) * (1.0f / dt);
        const Q q = quat(s[i].orientation);
        s[i].localVelocity = toLocal(q, world);
        s[i].localAngularVelocity = toLocal(q, turnRate(quat(s[a].orientation), quat(s[b].orientation), dt));
    }
}

std::vector<DriveTrace> replayTraces(const ReplayFile& replay, const std::vector<std::string>& cars,
                                     const std::vector<FittedParts>& parts, const std::string& source) {
    std::vector<DriveTrace> out;
    for (size_t c = 0; c < replay.keys.size() && c < cars.size(); ++c) {
        DriveTrace t;
        t.source = source + ", car " + std::to_string(c);
        t.route = replay.route;
        t.car = cars[c];
        if (c < parts.size()) t.parts = parts[c];
        t.partsGiven = true;
        t.player = false;  // the demo's cars are opponents
        t.wet = replay.weather == 2;
        t.blendControls = true;
        for (const ReplayKey& k : replay.keys[c]) {
            if (!t.samples.empty() && k.time <= t.samples.back().time) continue;
            TraceSample s;
            s.time = k.time;
            s.centre = k.position;
            s.orientation = {k.qx, k.qy, k.qz, k.qw};
            s.wheelSpin = k.wheelSpin;
            s.rpm = k.rpm;
            s.gear = k.gear;
            s.controls.throttle = k.throttle;
            s.controls.brake = k.brake ? 0.5f : 0.0f;  // as the game's replay plays a key's brake bit
            s.controls.steering = k.steering;
            s.controls.nitro = k.nitro;
            t.samples.push_back(s);
        }
        fillVelocities(t);
        out.push_back(std::move(t));
    }
    return out;
}

} // namespace game
