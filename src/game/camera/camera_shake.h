#pragma once

// The chase camera's shake: the view drifts towards a random tilt along a
// cosine ease, then picks the next. How big and how quick the tilts are
// comes from the car (its wheels' slip, nitro and speed): mostly a slow
// drift, now and then a big jolt. Docs: docs/formats/cameras.md, "Zoom,
// shake and blur (nitro)".

#include <random>

namespace game {

class CameraShake {
public:
    struct Car {
        float slip = 0;  // the wheels' largest spin, slide and lateral share, added
        bool nitro = false;
        float speed = 0;  // m/s
    };
    void update(const Car& car, float seconds);

    // This frame's tilt, added to the camera's heading and pitch (radians).
    float pitch() const { return pitch_; }
    float yaw() const { return yaw_; }

private:
    // How the next tilt is drawn: its amplitude (a share of a quarter turn)
    // and the time to reach it (scaled by the angle travelled).
    struct Profile {
        float amplitudeMin = 0, amplitudeMax = 0;
        float lengthMin = 0, lengthMax = 0;
    };
    void ease(const Profile& profile, float seconds);
    float roll();  // 0..1

    float timer_ = 0, length_ = 0;
    float fromPitch_ = 0, fromYaw_ = 0, toPitch_ = 0, toYaw_ = 0;
    float pitch_ = 0, yaw_ = 0;
    std::minstd_rand random_{1};
};

} // namespace game
