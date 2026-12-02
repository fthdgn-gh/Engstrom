#include "game/camera/camera_shake.h"

#include <algorithm>
#include <cmath>

namespace game {

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kYawShare = 0.1f;  // the tilt's yaw is a tenth of its pitch

} // namespace

float CameraShake::roll() {
    return float(random_() - random_.min()) / float(random_.max() - random_.min());
}

void CameraShake::update(const Car& car, float seconds) {
    // Size A from the slip, nitro and speed; pace T, ten times quicker with
    // nitro; with probability 10 A dt a frame a big jolt, else the drift.
    const float v = car.speed * 0.01f;
    const float nitro = car.nitro ? 1.0f : 0.0f;
    const float p = car.p >= 0.0f ? car.p : car.nitro ? 0.5f : 0.2f + 0.001f * car.speed;
    const float pace = (car.nitro ? 0.02f : 0.2f) * car.q / (0.01f + v);
    const float size = (car.slip + 1.4f * nitro + 1.5f * v) * p;
    const bool jolt = roll() * 0.1f < size * seconds;
    const float drift = 1.0f / (1.0f + v);
    const Profile profile = jolt ? Profile{size * 0.01f, size * 0.02f, pace * 6.0f, pace * 8.0f}
                                 : Profile{size * 0.001f, size * 0.004f, drift * pace * 8.0f, drift * pace * 10.0f};
    ease(profile, seconds);
}

void CameraShake::retarget(const Profile& profile) {
    // The next tilt: a random direction off straight ahead.
    length_ = profile.lengthMin + (profile.lengthMax - profile.lengthMin) * roll();
    const float tilt = (profile.amplitudeMin + (profile.amplitudeMax - profile.amplitudeMin) * roll()) * kPi * 0.5f;
    const float around = (roll() - 0.5f) * 2.0f * kPi;
    const float x = std::sin(around) * std::sin(tilt), y = -std::cos(around) * std::sin(tilt), z = std::cos(tilt);
    fromPitch_ = toPitch_;
    fromYaw_ = toYaw_;
    toPitch_ = std::atan2(y, std::sqrt(x * x + z * z));
    toYaw_ = std::atan2(x, z) * kYawShare;
    length_ *= std::max(std::fabs(toPitch_ - fromPitch_), std::fabs(toYaw_ - fromYaw_));
}

void CameraShake::jolt(float amplitude, float length) {
    // docs/formats/cameras.md, "Zoom, shake and blur": the timer starts
    // again towards a new tilt, picked as the shake picks its own.
    timer_ = 0.0f;
    retarget({amplitude, amplitude * 1.25f, length, length * 1.25f});
}

void CameraShake::ease(const Profile& profile, float seconds) {
    if (seconds <= 0.0f) return;
    timer_ += seconds;
    if (timer_ >= length_) {
        timer_ = 0.0f;
        retarget(profile);
    }
    const float t = length_ > 0.0f ? (std::sin(timer_ / length_ * kPi - kPi * 0.5f) + 1.0f) * 0.5f : 1.0f;
    pitch_ = fromPitch_ + (toPitch_ - fromPitch_) * t;
    yaw_ = fromYaw_ + (toYaw_ - fromYaw_) * t;
}

} // namespace game
