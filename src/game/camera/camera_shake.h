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
        // The camera's own scale on the shake's size and pace: the chase
        // camera's (p < 0) is 0.2 + 0.001 x speed (0.5 with nitro) and 2;
        // the in-car view's 0.35 and 1.2.
        float p = -1.0f, q = 2.0f;
    };
    void update(const Car& car, float seconds);
    // A crash's jolt: at once a new tilt of `amplitude` to 1.25 x it, reached
    // in `length` to 1.25 x it (scaled by the angle), the eased tilt so far kept.
    void jolt(float amplitude, float length);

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
    void retarget(const Profile& profile);  // the next tilt, from the last target
    float roll();                           // 0..1

    float timer_ = 0, length_ = 0;
    float fromPitch_ = 0, fromYaw_ = 0, toPitch_ = 0, toYaw_ = 0;
    float pitch_ = 0, yaw_ = 0;
    std::minstd_rand random_{1};
};

} // namespace game
