#include "game/race/trace_windows.h"

#include "game/audio/car_effects.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace game {

namespace {

constexpr float kDegrees = 57.29578f;

// The trace's controls and gear at `time`, between samples k and k + 1.
void controlsAt(const DriveTrace& t, size_t k, float time, physics::VehicleControls& c, int& gear) {
    const TraceSample& a = t.samples[k];
    c = a.controls;
    gear = a.gear;
    if (!t.blendControls || k + 1 >= t.samples.size()) return;
    const TraceSample& b = t.samples[k + 1];
    const float w = std::clamp((time - a.time) / (b.time - a.time), 0.0f, 1.0f);
    c.throttle = a.controls.throttle + (b.controls.throttle - a.controls.throttle) * w;
    c.steering = a.controls.steering + (b.controls.steering - a.controls.steering) * w;
    if (w >= 0.5f) {  // the later key's
        c.brake = b.controls.brake;
        c.handbrake = b.controls.handbrake;
        c.nitro = b.controls.nitro;
        gear = b.gear;
    }
}

void seed(physics::Vehicle& v, const TraceSample& s) {
    physics::Vehicle::DriveState d;
    d.motion.centre = s.centre;
    d.motion.orientation = s.orientation;
    d.motion.localVelocity = s.localVelocity;
    d.motion.localAngularVelocity = s.localAngularVelocity;
    d.wheels = s.wheelSpin;
    d.rpm = s.rpm;
    d.gear = s.gear;
    d.clutch = s.clutch >= 0.0f ? s.clutch : (s.gear == 1 ? 0.0f : 1.0f);
    d.brakeMu = s.brakeMu;
    d.tyreLateralMu = s.tyreLateralMu;
    v.setDriveState(d);
}

// Drives `v` from sample a to sample b as the race steps a car (its
// off-road drag, the step, the tilt limit, the scrape); the steps where the
// body touched the track.
int drive(physics::Vehicle& v, OffroadDrag& offroad, const DriveTrace& t, size_t a, size_t b,
          const physics::CollisionMesh* ground, float longest) {
    int touched = 0;
    for (size_t k = a; k < b; ++k) {
        const float gap = t.samples[k + 1].time - t.samples[k].time;
        // Keys (blended): split into steps of the race's length. A sample
        // every frame: as the game steps a frame, once up to 0.05 s, twice
        // up to 0.1 s, else three times.
        const int n = t.blendControls ? std::max(1, int(std::lround(gap / longest)))
                      : gap > 0.1f    ? 3
                      : gap > 0.05f   ? 2
                                      : 1;
        const float dt = gap / float(n);
        for (int m = 0; m < n; ++m) {
            physics::VehicleControls c;
            int gear = 2;
            controlsAt(t, k, t.samples[k].time + float(m) * dt, c, gear);
            if (gear != v.gear()) v.setGear(gear);
            offroad.apply(v, dt, t.wet);
            v.step(dt, c, ground);
            v.limitTilt();
            v.scrape(dt);
            const auto contacts = v.bodyContacts();
            if (contacts.rigid + contacts.spring > contacts.withCars) ++touched;
        }
    }
    return touched;
}

float yawOf(const std::array<float, 4>& o) {  // x, y, z, w: the nose's direction about y
    const float x = o[0], y = o[1], z = o[2], w = o[3];
    const float fx = 2 * (x * z + w * y), fz = 1 - 2 * (x * x + y * y);
    return std::atan2(fx, fz);
}

float wrapDegrees(float d) {
    while (d > 180.0f) d -= 360.0f;
    while (d < -180.0f) d += 360.0f;
    return d;
}

} // namespace

const char* windowKindName(WindowKind kind) {
    switch (kind) {
        case WindowKind::Contact:
            return "contact";
        case WindowKind::Air:
            return "air";
        case WindowKind::Braking:
            return "braking";
        case WindowKind::Cornering:
            return "cornering";
        case WindowKind::Slow:
            return "slow";
        default:
            return "straight";
    }
}

std::vector<WindowError> compareWindows(const DriveTrace& trace, const physics::Vehicle& prototype,
                                        const physics::CollisionMesh* ground, const WindowOptions& options) {
    std::vector<WindowError> out;
    const std::vector<TraceSample>& s = trace.samples;
    float nextStart = s.empty() ? 0.0f : s.front().time;
    for (size_t i = 1; i < s.size(); ++i) {
        if (s[i].time + 1e-4f < nextStart) continue;
        size_t j = i;
        while (j < s.size() && s[j].time < s[i].time + options.length - 1e-4f) ++j;
        if (j >= s.size()) break;
        nextStart = s[i].time + options.stride;

        physics::Vehicle v = prototype;
        v.automatic = false;  // the trace's gears
        OffroadDrag offroad(69069u);
        // A lead-in from the sample before, so the contacts the first step
        // reads (the off-road drag's, the scrape's) are the car's own there.
        seed(v, s[i - 1]);
        drive(v, offroad, trace, i - 1, i, ground, options.step);
        seed(v, s[i]);
        int wheelsDown = 0;
        for (int w = 0; w < v.wheelCount(); ++w) wheelsDown += v.wheelInfo(w).contact ? 1 : 0;
        const int touched = drive(v, offroad, trace, i, j, ground, options.step);

        WindowError e;
        e.start = s[i].time;
        e.length = s[j].time - s[i].time;
        float brake = 0, steer = 0;
        for (size_t k = i; k < j; ++k) {
            brake = std::max({brake, s[k].controls.brake, s[k].controls.handbrake});
            steer = std::max(steer, std::fabs(s[k].controls.steering));
        }
        const float speed = std::fabs(s[i].localVelocity.z);
        e.kind = touched > 0                                                      ? WindowKind::Contact
                 : wheelsDown < 2                                                 ? WindowKind::Air
                 : brake > 0.1f                                                   ? WindowKind::Braking
                 : steer > 0.2f || std::fabs(s[i].localAngularVelocity.y) > 0.15f ? WindowKind::Cornering
                 : speed < 2.0f                                                   ? WindowKind::Slow
                                                                                  : WindowKind::Straight;
        const physics::Vehicle::Motion m = v.motion();
        const TraceSample& end = s[j];
        e.position = std::sqrt(core::dot(m.centre - end.centre, m.centre - end.centre)) * 100.0f;
        e.heading = wrapDegrees((yawOf(m.orientation) - yawOf(end.orientation)) * kDegrees);
        e.speed = m.localVelocity.z - end.localVelocity.z;
        e.lateral = m.localVelocity.x - end.localVelocity.x;
        e.yawRate = (m.localAngularVelocity.y - end.localAngularVelocity.y) * kDegrees;
        e.rpm = v.rpm() - end.rpm;
        out.push_back(e);
    }
    return out;
}

std::vector<std::string> summarizeWindows(const std::vector<WindowError>& windows) {
    std::vector<std::string> lines;
    char buf[256];
    std::snprintf(buf, sizeof buf, "%-10s %5s  %-13s %-13s %-13s %-13s %-13s %-13s", "kind", "n", "position cm",
                  "heading deg", "speed m/s", "lateral m/s", "yaw deg/s", "rpm");
    lines.push_back(buf);
    lines.push_back("           (each: median / 90th percentile of the size)");
    const auto row = [&](const char* name, const std::vector<const WindowError*>& ws) {
        if (ws.empty()) return;
        const auto stat = [&](float WindowError::* f) {
            std::vector<float> v;
            for (const WindowError* w : ws) v.push_back(std::fabs(w->*f));
            std::sort(v.begin(), v.end());
            const float median = v[v.size() / 2], p90 = v[std::min(v.size() - 1, v.size() * 9 / 10)];
            char cell[32];
            std::snprintf(cell, sizeof cell, "%.2f / %.2f", median, p90);
            return std::string(cell);
        };
        std::snprintf(buf, sizeof buf, "%-10s %5zu  %-13s %-13s %-13s %-13s %-13s %-13s", name, ws.size(),
                      stat(&WindowError::position).c_str(), stat(&WindowError::heading).c_str(),
                      stat(&WindowError::speed).c_str(), stat(&WindowError::lateral).c_str(),
                      stat(&WindowError::yawRate).c_str(), stat(&WindowError::rpm).c_str());
        lines.push_back(buf);
    };
    std::vector<const WindowError*> all;
    for (const WindowError& w : windows) all.push_back(&w);
    for (int k = 0; k <= int(WindowKind::Straight); ++k) {
        std::vector<const WindowError*> ws;
        for (const WindowError& w : windows) {
            if (int(w.kind) == k) ws.push_back(&w);
        }
        row(windowKindName(WindowKind(k)), ws);
    }
    row("all", all);
    return lines;
}

} // namespace game
