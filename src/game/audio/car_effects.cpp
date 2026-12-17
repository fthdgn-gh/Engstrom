#include "game/audio/car_effects.h"

#include <algorithm>
#include <cmath>

namespace game {

namespace {

constexpr float kFlat = 0.5f;         // a contact on steeper ground makes no effects
constexpr float kCrunch = 0.085f;     // m of compression in a step (the player's car)
constexpr float kImpulseMin = 50.0f;  // cm/s: lighter knocks make nothing
constexpr float kImpulseMax = 100000.0f;
constexpr float kCrashScale = 0.0004f;    // the crash amount per cm/s of impulse
constexpr float kScrapePerSpeed = 0.04f;  // the scrape level per m/s
constexpr float kScrapeDecay = 5.0f;      // per second
constexpr float kPitchPerSpeed = 200.0f;  // skid and scrape pitch per m/s
constexpr float kPitchBase = 30000.0f;
constexpr float kPitchSpread = 8000.0f;  // the skid's random offset, +-4000

float clamp01(float v) {
    return std::clamp(v, 0.0f, 1.0f);
}

} // namespace

void CarEffects::update(const physics::Vehicle& car, float seconds, bool player, bool contactTick) {
    // Each wheel's slip values: from its contact point's speed
    // V, the tyre's slip velocity S and its load Fz.
    const int count = std::min(car.wheelCount(), 4);
    bool allDown = true;
    float sumSpin = 0, sumSlide = 0, sumLateral = 0;
    for (int i = 0; i < count; ++i) {
        const physics::Vehicle::WheelInfo& info = car.wheelInfo(i);
        Wheel& w = wheels_[size_t(i)];
        w.contact = info.contact && info.flat > kFlat;
        if (!w.contact) {
            w.spin = w.slide = w.lateral = 0.0f;
            allDown = false;
            continue;
        }
        if (info.surfaceType != w.surface) pitchOffset_ = 0.0f;  // a new surface: a new offset
        w.surface = info.surfaceType;
        w.point = info.contactPoint * 100.0f;
        w.lastCompression = w.compression;
        w.compression = info.compression;

        const float v = info.contactSpeed;
        const float s = std::sqrt(core::dot(info.slipVelocity, info.slipVelocity));
        const float fz = info.load;
        float a = v > 0.0f ? 30.0f * s / std::sqrt(v) : 0.0f;
        if (a < (w.surface == 0 ? 100.0f : 10.0f)) a = 0.0f;  // sliding needs more on tarmac
        float b = v > 0.0f ? 40.0f * s / v : 0.0f;
        if (b < 100.0f) b = 0.0f;
        w.lateral = v > 4.0f ? clamp01(std::fabs(info.slipVelocity.x) / v) : 0.0f;
        const float spin =
            v < 0.15f ? 0.0f : clamp01(fz * (b - 4.0f) / 20000.0f * 10.0f / ((v - 8.0f) * (v - 8.0f) + 10.0f));
        w.spin = 0.5f * w.spin + 0.5f * spin;
        const float slide = v < 1.0f ? 0.0f : clamp01(fz * (v / 80.0f) * (a - 2.0f) / 30000.0f - w.spin);
        w.slide = 0.3f * w.slide + 0.7f * slide;

        sumSpin += w.spin;
        sumSlide += w.slide;
        sumLateral += w.lateral;
        // The crunch: the suspension jumping in one step.
        if (player && std::fabs(w.compression - w.lastCompression) >= kCrunch) ++crunches_[size_t(i)];
    }
    {
        int down = 0;
        for (int i = 0; i < count; ++i) down += wheels_[size_t(i)].contact;
        const auto off = [&](int i) { return i >= count || !wheels_[size_t(i)].contact; };
        onItsSide_ = down == 2 && ((off(0) && off(2)) || (off(1) && off(3)));
    }
    averageSpin_ = sumSpin * 0.25f;
    averageSlide_ = sumSlide * 0.25f;
    averageLateral_ = sumLateral * 0.25f;

    // The skid sound: the wheel skidding most, its surface's
    // sample; a wheel off the ground draws a new pitch offset.
    if (!allDown) pitchOffset_ = 0.0f;
    int most = 0;
    float mostShown = -1.0f;
    for (int i = 0; i < count; ++i) {
        const Wheel& w = wheels_[size_t(i)];
        const float shown = w.contact ? clamp01(w.slide + w.spin) : 0.0f;
        if (shown > mostShown) {
            mostShown = shown;
            most = i;
        }
    }
    const Wheel& w = wheels_[size_t(most)];
    skidAmount_ = 4.0f * w.lateral + w.slide + w.spin;
    if (w.surface >= 0) skidOffRoad_ = w.surface != 0;  // sand and grass share the gravel skid
    if (pitchOffset_ == 0.0f) {
        pitchOffset_ = (float(random_() % 32768) / 32767.0f - 0.5f) * kPitchSpread;  // rand() / 32767
    }
    const core::Vec3 velocity = car.velocity();
    const float speed = std::sqrt(core::dot(velocity, velocity));
    skidPitch_ = int(kPitchPerSpeed * speed + pitchOffset_ + kPitchBase);

    // Knocks: the impulse is twice the change of velocity in a
    // step, in cm/s, four times that when the step's last rigid contact is
    // against another car; the scrape follows the speed (against that car's).
    // Only rigid contacts count: bottoming out (spring contacts) knocks
    // nothing (docs/formats/damage.md, "Knocks").
    const physics::Vehicle::BodyContactCounts hits = car.bodyContacts();
    if (!started_) {
        lastVelocity_ = velocity;
        started_ = true;
    }
    float impulse =
        std::min(2.0f * 100.0f * std::sqrt(core::dot(velocity - lastVelocity_, velocity - lastVelocity_)), kImpulseMax);
    core::Vec3 relative = lastVelocity_;
    if (hits.lastRigidOnCar) {
        relative = relative - hits.lastRigidOtherVelocity;
        impulse *= 4.0f;
    }
    lastVelocity_ = velocity;
    // The game runs the rest on every other tick: a knock sees that tick's
    // change of velocity alone, and the scrape fades only then (2.5 a
    // second in all).
    if (!contactTick) {
        knockImpulse_ = 0.0f;
        return;
    }
    const bool touching = hits.rigid > 0 && impulse >= kImpulseMin;
    knockImpulse_ = touching ? impulse : 0.0f;
    if (touching) {
        // A crash, sized by the impulse: colsmall, colmedium or colbig.
        crashAmount_ = clamp01(kCrashScale * impulse);
        crashSize_ = std::min(2, int(2.0f * crashAmount_));
        crashPoint_ = hits.rigidPoint;
        ++crashes_;
        const float s = std::sqrt(core::dot(relative, relative));
        scrapePitch_ = int(kPitchPerSpeed * s + kPitchBase);
        scrapeLevel_ = std::max(scrapeLevel_, clamp01(kScrapePerSpeed * s));
    }
    scrapeLevel_ = std::max(0.0f, scrapeLevel_ - kScrapeDecay * seconds);
}

void OffroadDrag::apply(physics::Vehicle& car, float seconds, bool wet) {
    // The surfaces' factors: TARMAC_DRY, SAND_DRY, GRASS_DRY,
    // TARMAC_WET, SAND_WET, GRASS_WET.
    constexpr float kFactor[6] = {0.0f, -20.0f, -5.0f, 0.0f, -10.0f, -5.0f};
    const core::Vec3 v = car.localVelocity();
    const float speed = std::sqrt(core::dot(v, v));
    const float chance = clamp01(speed / 5.0f * seconds);
    joltChance_ = 0.0f;
    jolted_ = false;
    core::Vec3 force, torque;
    for (int i = 0; i < car.wheelCount() && i < 4; ++i) {
        const physics::Vehicle::WheelInfo& info = car.wheelInfo(i);
        if (!info.contact || info.flat <= kFlat) continue;
        if (info.surfaceType == 0) {
            level_ = 0.0f;
            continue;
        }
        joltChance_ = chance;
        const float target = kFactor[std::clamp(info.surfaceType, 0, 2) + (wet ? 3 : 0)];
        if (target < 0.0f && target < level_) level_ -= 0.1f;
        const float k = i < 2 ? level_ * 0.3f : level_;
        core::Vec3 f = v * (k * speed);
        if (float(random_() % 32768) / 32767.0f < chance) {
            (void)random_();  // two draws the game discards
            (void)random_();
            const float jolt = (float(random_() % 32768) / 32767.0f - 0.5f) * 500.0f;
            jolted_ = true;
            f = f + core::Vec3{jolt, jolt, jolt};
        }
        const core::Vec3 r = info.centre * 0.01f;  // m
        const core::Vec3 t = core::cross(r, f);
        force = force + f;
        torque = torque + core::Vec3{t.x * -0.002f, t.y * 0.0002f, t.z * -0.002f};
    }
    car.addExternalForce(force, torque);
}

} // namespace game
