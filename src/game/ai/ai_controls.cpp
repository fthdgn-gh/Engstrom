#include "game/ai/ai_controls.h"

#include <algorithm>
#include <cmath>

namespace game {

namespace {

constexpr float kPi = 3.14159265f;

constexpr float kLookAheadMin = 50.0f, kLookAheadMax = 1750.0f;  // cm
constexpr float kLookAheadPower = 1.8f;                          // of the forward speed

constexpr float kOffsetRange = 1200.0f;    // cm off the line for a full correction
constexpr float kOffsetRateRange = 70.0f;  // cm closed a step for full damping
constexpr float kCorrection = kPi / 4.0f;
constexpr float kFadeIn = 0.1f;      // of the correction a second of racing
constexpr float kPullSpeed = 10.0f;  // m/s before the pull towards the line starts
constexpr float kPullRate = 80.0f;   // cm/s at full strength
constexpr float kPullRamp = 0.025f;  // its strength per m/s

constexpr float kStraight = 0.2f;         // bend measure below this: no limit
constexpr float kNoLimit = 500.0f;        // m/s
constexpr float kCornerSpeed = 109.515f;  // m/s at the gentlest bend
constexpr float kSkillSpeed = 71.52f;     // m/s; slower corners depend on skill
constexpr float kDeadBand = 1.0f;         // m/s either side of the target: coast
constexpr float kThrottleRange = 15.0f;   // m/s short of the target for full throttle
constexpr float kBrakeRange = 10.0f;      // m/s over for full brake
constexpr float kMaxBrake = 0.95f;

float sign(float v) {
    return v < 0.0f ? -1.0f : 1.0f;
}

} // namespace

float lookAhead(float forwardSpeed) {
    if (forwardSpeed <= 0.0f) return kLookAheadMin;
    return std::clamp(std::pow(forwardSpeed, kLookAheadPower), kLookAheadMin, kLookAheadMax);
}

float headingError(core::Vec3 heading, core::Vec3 aim) {
    const float angle = std::acos(std::clamp(core::dot(heading, aim), -1.0f, 1.0f));
    return heading.z * aim.x - heading.x * aim.z < 0.0f ? -angle : angle;
}

float steeringShape(float angle) {
    return 0.5f * (angle + angle * std::fabs(angle));
}

float cornerSpeed(float bend, float skill, float minCornerSpeed) {
    if (bend < kStraight) return kNoLimit;
    const float x = 1.0f - (bend - kStraight) * 1.25f;
    const float corner = kCornerSpeed * x * x + minCornerSpeed;
    const float f = std::pow(std::min(corner, kSkillSpeed) / kSkillSpeed, 3.0f);
    return corner * (f + (1.0f - f) * skill);
}

SpeedControl speedControl(float speed, float target) {
    SpeedControl c;
    const float over = speed - target;
    if (over < -kDeadBand) {
        c.throttle = std::clamp(-over / kThrottleRange, 0.0f, 1.0f);
    } else if (over > kDeadBand) {
        c.brake = std::clamp(over / kBrakeRange, 0.0f, kMaxBrake);
    }
    return c;
}

float LineKeeper::correct(physics::Vehicle& car, const LineOffset& at, const Input& in, float seconds) {
    const float offset = at.offset;

    // The pull: near its line at speed and roughly facing along it, the car
    // is moved towards the line, ramped in over a second.
    if (pulls && in.forward > kPullSpeed && std::fabs(offset) < kOffsetRange && std::fabs(in.angle) < 1.0f) {
        const core::Mat4 m = car.placement();
        core::Vec3 off{m.m[3] - at.point.x, 0.0f, m.m[11] - at.point.z};
        const float most = std::clamp(in.forward * kPullRamp, 0.0f, 1.0f) * kPullRate * seconds * pull_;
        const float length = std::sqrt(core::dot(off, off));
        if (length > most) off = off * (most / length);
        car.moveBy(off * -1.0f);
        pull_ = std::min(1.0f, pull_ + seconds);
    } else {
        pull_ = 0.0f;
    }

    // Steering back, damped while the offset shrinks; weak on straights and
    // faded in over the first 10 s.
    const float e = std::clamp(offset / kOffsetRange, -1.0f, 1.0f);
    const float de = std::clamp((lastOffset_ - offset) / kOffsetRateRange, -1.0f, 1.0f);
    lastOffset_ = offset;
    float correction = -e * e * sign(e) * kCorrection;
    if (sign(de) == sign(e)) correction += de * de * sign(e) * kCorrection;
    return std::clamp(in.raceTime * kFadeIn, 0.0f, 1.0f) * std::clamp(2.0f * in.bend, 0.1f, 1.0f) * correction;
}

} // namespace game
