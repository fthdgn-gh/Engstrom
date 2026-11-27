#include "game/race/force_feedback.h"

#include <algorithm>
#include <cmath>

namespace game {

namespace {

constexpr float kLevel = 10000.0f;  // DirectInput's full scale

float clamp01(float v) {
    return std::clamp(v, 0.0f, 1.0f);
}

} // namespace

float feedbackScale(const FeedbackCar& c, float strength) {
    // docs/formats/force-feedback.md, "The shared terms".
    const float f = ((2.0f - c.spin[1] - c.slide[1]) + (2.0f - c.spin[0] - c.slide[0])) / 4.0f;
    const float dip = 0.5f * (c.suspension[0] + c.suspension[1]) + 10.0f - 0.5f * (c.suspension[2] + c.suspension[3]);
    const float g = 2.0f * std::clamp(0.1f * dip - 0.25f, 0.5f, 1.2f) - 0.5f;
    return std::clamp(f * (strength + 0.5f) * g, 0.0f, 100.0f);
}

WheelEffects WheelFeedback::update(const FeedbackCar& car, float strength, float seconds) {
    // The drawn heights move towards the wheels' by at most 150 cm/s.
    for (size_t i = 0; i < drawn_.size(); ++i) {
        if (!started_) {
            drawn_[i] = car.suspension[i];
            continue;
        }
        const float step = 150.0f * seconds;
        drawn_[i] += std::clamp(car.suspension[i] - drawn_[i], -step, step);
    }
    started_ = true;
    FeedbackCar c = car;
    c.suspension = drawn_;
    const float k = feedbackScale(c, strength);
    const float v = c.speed;
    WheelEffects e;
    // The centring spring: stiffer with speed (the port keeps it within
    // the device's range).
    e.springCoefficient = clamp01(std::trunc(937.5f * v) / kLevel);
    e.springSaturation = clamp01(std::trunc(125.0f * k * v) / kLevel);
    // The body's roll: the front wheels' difference, by the suspension part.
    const float d = (drawn_[0] - drawn_[1]) * (c.suspensionPart + 1.0f) / 2.0f;
    const float amount = std::trunc(std::min(std::trunc(std::fabs(d) / 12.0f * 255.0f), 200.0f) * k * 50.0f);
    e.push = std::clamp((d > 0.0f ? amount : -amount) / kLevel, -1.0f, 1.0f);
    // The damper, gone from 20 m/s.
    e.damper = clamp01(std::trunc(std::clamp(3.5f * (20.0f - v), 0.0f, 70.0f) * k * 50.0f) / kLevel);
    // A crash: square jolts from the front or the back, else a push from the side.
    if (c.crash > 0.1f) {
        if (c.crashDirection.z > 0.95f) {
            e.jolt = WheelEffects::Jolt::Front;
            e.joltMagnitude = clamp01(std::trunc(c.crash * 255.0f) / kLevel);
        } else if (c.crashDirection.z < -0.95f) {
            e.jolt = WheelEffects::Jolt::Rear;
            e.joltMagnitude = clamp01(std::trunc(c.crash * 180.0f) / kLevel);
        } else {
            e.jolt = WheelEffects::Jolt::Side;
            const float m = clamp01(std::trunc(c.crash * 255.0f) / kLevel);
            e.joltMagnitude = c.crashDirection.x >= 0.0f ? m : -m;
        }
    }
    // The road off tarmac (either front wheel), from 1 m/s; the nitro takes it over.
    if ((c.surface[0] != 0 || c.surface[1] != 0) && v >= 1.0f) {
        e.rumble = true;
        e.rumbleMagnitude = clamp01(std::trunc(k * 3000.0f) / kLevel);
        e.rumblePeriodMs = std::min(std::trunc(std::clamp(200.0f - 9.0f * v, 20.0f, 200.0f)), 150.0f);
    }
    if (c.nitro) {
        e.rumble = true;
        e.rumbleMagnitude = clamp01(std::trunc((c.nitroPart * 140.0f - 110.0f) * 20.0f * k) / kLevel);
        e.rumblePeriodMs = 30.0f;
    }
    e.airborne = !c.contact[0] && !c.contact[1];
    return e;
}

PadRumble PadRumbleRules::step(const PadCar& c, float seconds) {
    // docs/formats/force-feedback.md, "A pad's motors": each motor the
    // highest of its rules this step, in the game's order.
    float a = 0.0f, b = 0.0f;
    const auto raise = [](float& m, float v) { m = std::max(m, v); };
    if (c.averageSlide > 0.3f) raise(b, c.averageSlide);
    if (c.averageSpin > 0.3f) raise(b, c.averageSpin);
    if (c.averageLateral > 0.05f) raise(b, c.averageLateral + 0.2f);
    if (c.bodyContact) raise(b, clamp01(0.025f * c.forwardSpeed));
    raise(a, c.crash);
    if (c.touchdown) raise(a, 1.0f);
    if (c.nitro) {
        const float k = c.extremeNitro ? 0.2f : 1.0f;
        raise(a, k);
        raise(b, k);
    }
    if (c.upshift && c.forwardSpeed > 2.0f && !c.autoGearsOption) raise(a, 1.0f);
    if (c.steeringDamaged && c.forwardSpeed > 10.0f) {
        // A pulse: 1.5 s on, 1.5 s off.
        damageTimer_ += seconds;
        if (damageTimer_ > 3.0f) damageTimer_ = 0.0f;
        if (damageTimer_ > 1.5f) raise(a, std::clamp(0.04f * (c.forwardSpeed - 10.0f), 0.0f, 0.7f));
    }
    if (c.joltChance > 0.0f) {
        raise(b, c.joltChance);
        if (c.jolt) raise(a, 1.0f);
    }
    return {clamp01(a), clamp01(b)};
}

} // namespace game
