#include "net/lan/remote_car.h"

#include <algorithm>
#include <cmath>

namespace net::lan {

namespace {

using Quat = std::array<float, 4>;  // x, y, z, w
using Vec = std::array<float, 3>;

constexpr float kBlend = 0.07f;
constexpr float kHeightBlend = 0.21f;
constexpr float kJumpAcross = 30.0f;
constexpr float kJumpUp = 3.0f;

Vec cross(const Vec& a, const Vec& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

// v turned by q: v + 2w(u x v) + 2u x (u x v).
Vec rotate(const Quat& q, const Vec& v) {
    const Vec u = {q[0], q[1], q[2]};
    const Vec t = cross(u, v);
    const Vec tt = cross(u, t);
    return {v[0] + 2 * (q[3] * t[0] + tt[0]), v[1] + 2 * (q[3] * t[1] + tt[1]), v[2] + 2 * (q[3] * t[2] + tt[2])};
}

Quat multiply(const Quat& a, const Quat& b) {
    return {
        a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
        a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]};
}

Quat normalised(Quat q) {
    const float n = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (n <= 0) return {0, 0, 0, 1};
    for (float& c : q) c /= n;
    return q;
}

// From `from` towards `to` by t, the short way round.
Quat slerp(const Quat& from, Quat to, float t) {
    float c = from[0] * to[0] + from[1] * to[1] + from[2] * to[2] + from[3] * to[3];
    if (c < 0) {
        c = -c;
        for (float& v : to) v = -v;
    }
    float a = 1 - t, b = t;
    if (c < 0.9995f) {
        const float angle = std::acos(c);
        const float s = std::sin(angle);
        a = std::sin((1 - t) * angle) / s;
        b = std::sin(t * angle) / s;
    }
    return normalised(
        {a * from[0] + b * to[0], a * from[1] + b * to[1], a * from[2] + b * to[2], a * from[3] + b * to[3]});
}

float mix(float current, float target, float t) {
    return current + (target - current) * t;
}

} // namespace

CarState extrapolate(const CarState& s, float seconds) {
    CarState out = s;
    const Vec v = rotate(s.orientation, s.velocity);
    for (int i = 0; i < 3; ++i) out.position[i] += v[i] * seconds;
    const Quat w = {s.angularVelocity[0], s.angularVelocity[1], s.angularVelocity[2], 0};
    const Quat d = multiply(s.orientation, w);
    Quat q = s.orientation;
    for (int i = 0; i < 4; ++i) q[i] += 0.5f * seconds * d[i];
    out.orientation = normalised(q);
    return out;
}

bool RemoteCar::receive(float clock, const CarState& s) {
    if (!has_) {
        lag_ = 0;
        jump_ = true;
    } else {
        const float sinceLast = clock - clock_;
        if (sinceLast <= 0) return false;
        if (s.putBack) {
            lag_ = 0;
            jump_ = true;
        } else {
            lag_ -= sinceLast;
        }
    }
    clock_ = clock;
    state_ = s;
    has_ = true;
    lag_ = std::clamp(lag_, -kMostLag, kMostLag) * kLagShrink;
    if (!s.paused) state_ = extrapolate(state_, lag_);
    return true;
}

void RemoteCar::step(float seconds) {
    if (!has_) return;
    if (state_.paused) {
        jump_ = true;
    } else {
        state_ = extrapolate(state_, seconds);
    }
    lag_ += seconds;
}

bool RemoteCar::takeJump() {
    const bool j = jump_;
    jump_ = false;
    return j;
}

BodyMotion blendTowards(const BodyMotion& current, const CarState& target) {
    BodyMotion out;
    for (int i : {0, 2}) {
        const float d = target.position[i] - current.position[i];
        out.position[i] =
            std::fabs(d) > kJumpAcross ? target.position[i] : mix(current.position[i], target.position[i], kBlend);
    }
    const float dy = target.position[1] - current.position[1];
    out.position[1] =
        std::fabs(dy) > kJumpUp ? target.position[1] : mix(current.position[1], target.position[1], kHeightBlend);
    out.orientation = slerp(current.orientation, target.orientation, kBlend);
    for (int i = 0; i < 3; ++i) {
        out.velocity[i] = mix(current.velocity[i], target.velocity[i], kBlend);
        out.angularVelocity[i] = mix(current.angularVelocity[i], target.angularVelocity[i], kBlend);
    }
    for (int i = 0; i < 4; ++i) out.wheelSpin[i] = mix(current.wheelSpin[i], target.wheelSpin[i], kBlend);
    return out;
}

} // namespace net::lan
