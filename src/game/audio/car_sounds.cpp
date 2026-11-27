#include "game/audio/car_sounds.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace game {

namespace {

constexpr float kTransmissionDefault = 0.64f;
constexpr float kTransmissionScale = 0.25f;
constexpr float kTransmissionFrom = 40.0f, kTransmissionSpan = 5.0f;  // rad/s of the rear wheels
constexpr float kTransmissionDivisor = 10.0f;
constexpr float kTransmissionPitch = 250.0f;  // per rad/s over 48000
constexpr float kTurboPitchSpan = 110000.0f, kTurboPitchBase = 22000.0f, kTurboPitchCap = 0.8f;
constexpr float kTurboVolume = 0.15f, kTurboVolumeCap = 0.05f;
constexpr float kBlowOffBoost = 0.5f, kBlowOffBig = 0.85f, kBlowOffRearm = 0.2f;
constexpr float kBlowOffVolume = 0.64f, kBlowOffJitter = 2000.0f;
constexpr float kNitroLoopDelay = 0.2f;
constexpr float kSplutterRpm = 3000.0f, kSplutterChance = 0.8f, kSplutterCooldown = 0.001f;
constexpr float kRoadTopSpeed = 37.0f;  // m/s
constexpr float kRoadTarmac = 1.2f, kRoadSand = 2.0f;

} // namespace

CarSounds::CarSounds(const physics::Vehicle&, bool player, const Parts& parts, float transmissionGain, uint32_t seed)
    : player_(player),
      parts_(parts),
      transmissionGain_(transmissionGain != 0.0f ? transmissionGain : kTransmissionDefault),
      random_(seed ? seed : 1) {}

float CarSounds::random01() {
    return float(random_() - random_.min()) / float(random_.max() - random_.min());
}

float CarSounds::boost(const physics::Vehicle& car) const {
    return car.turboSpool();  // the turbo's spool, as the engine sound takes it
}

void CarSounds::tryBlowOff(const physics::Vehicle& car, const EngineSound& engine, bool force) {
    // : on lifting off (or an upshift) with boost up, once until
    // the throttle comes back.
    if (!parts_.turbo) return;
    const float b = boost(car);
    if (blowOffArmed_ && (force || engine.throttle() == 0.0f) && b > kBlowOffBoost) {
        blowOff = b < kBlowOffBig ? -1 : std::clamp(parts_.dump, 1, 4);
        blowOffVolume = engine.master() * kBlowOffVolume;
        blowOffPitch = 48000 + int(random01() * kBlowOffJitter - kBlowOffJitter / 2);
        blowOffArmed_ = false;
    }
}

void CarSounds::update(const physics::Vehicle& car, const EngineSound& engine, float dt) {
    gearUp = gearDown = nitroStart = nitroStop = false;
    blowOff = 0;
    splutter = 0;
    const float master = engine.master();

    // Gear changes: a clunk for the player's car; an upshift can blow off.
    const int gear = car.gear();
    if (gear_ >= 0 && gear != gear_) {
        if (gear > gear_) {
            gearUp = player_;
            tryBlowOff(car, engine, true);
        } else {
            gearDown = player_;
        }
    }
    gear_ = gear;

    // Transmission whine: the rear wheels' spin, the player's car only.
    float spin = 0;
    for (int w = 2; w < 4 && w < car.wheelCount(); ++w) spin += car.wheelInfo(w).spin * 0.5f;
    const float over = std::clamp(std::fabs(spin) - kTransmissionFrom, 0.0f, kTransmissionSpan);
    float level = 0;
    if (player_) {
        transmissionPitch = int(std::fabs(spin) * kTransmissionPitch + 48000.0f);
        const float gain = (spin < 0.0f && gear == 0 ? 2.0f : 1.0f) * kTransmissionScale * transmissionGain_;
        level = gain * over / kTransmissionDivisor;
    }
    transmissionOn = engine.onGain() * master * level;
    transmissionOff = engine.offGain() * master * level;

    // Turbo whistle (the player's), and the blow-off for any car.
    if (parts_.turbo) {
        const float b = boost(car);
        turboPitch = int(std::min(b * b, kTurboPitchCap) * kTurboPitchSpan) + int(kTurboPitchBase);
        turboVolume = player_ ? std::min(kTurboVolume * b, kTurboVolumeCap) * master : 0.0f;
        tryBlowOff(car, engine, false);
        if (engine.throttle() > kBlowOffRearm) blowOffArmed_ = true;
    }

    // Nitro: a start, then the loop after kNitroLoopDelay; off stops both.
    if (parts_.nitro) {
        const bool on = car.nitroOn();
        nitroVolume = master;
        if (on && !nitroWasOn_) {
            nitroStart = true;
            nitroDelay_ = kNitroLoopDelay;
        } else if (on) {
            nitroDelay_ -= dt;
            if (nitroDelay_ <= 0.0f) nitroLoop = true;
        } else if (nitroWasOn_) {
            nitroStop = true;
            nitroLoop = false;
        }
        nitroWasOn_ = on;
    }

    // Exhaust pops: lifting off above kSplutterRpm, now and then.
    const float pedal = car.throttle();
    splutterCooldown_ -= dt;
    if (player_ && parts_.exhaust && lastThrottle_ > engine.throttle() && engine.throttle() == 0.0f &&
        car.rpm() > kSplutterRpm && random01() > kSplutterChance && splutterCooldown_ < 0.0f) {
        splutter = (random_() & 1) ? 2 : 1;
        splutterCooldown_ = kSplutterCooldown;
    }
    lastThrottle_ = (pedal + engine.throttle()) * 0.5f;

    // Road noise: with speed; sand when any wheel is on sand or grass.
    const core::Vec3 v = car.velocity();  // m/s
    const float speed = std::clamp(std::sqrt(core::dot(v, v)), 0.0f, kRoadTopSpeed) / kRoadTopSpeed;
    roadSand = false;
    for (int w = 0; w < car.wheelCount(); ++w) {
        const auto& info = car.wheelInfo(w);
        if (info.contact && (info.surfaceType == 1 || info.surfaceType == 2)) roadSand = true;
    }
    roadVolume = speed * (roadSand ? kRoadSand : kRoadTarmac);
}

} // namespace game
