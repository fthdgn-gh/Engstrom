#pragma once

// The cameras before a race starts (docs/formats/cameras.md, "Track intro"):
//
// - TrackIntro plays a route's intro shots (assets::IntroCamera; the game's
//   camera mode 9; docs/formats/cameras.md, "Track intro (mode 9)"). The
//   race's start timer waits while it plays.
// - PreStartCamera is the sweep across the front of the grid that follows
//   (mode 10), looking at the player's car, while the start
//   timer runs down from 6 s; the chase camera takes over below 4 s.
//
// Units: centimetres, track space; angles in radians.

#include "assets/track/intro_camera.h"
#include "assets/track/route_spline.h"
#include "core/math.h"

#include <vector>

namespace physics {
class CollisionMesh;
}

namespace game {

class TrackIntro {
public:
    explicit TrackIntro(assets::IntroCamera camera);

    // One frame of `seconds`. False once the last shot has ended.
    bool update(float seconds);
    bool done() const { return done_; }

    core::Vec3 position() const { return position_; }
    core::Mat4 viewMatrix() const;
    float fovScale() const { return fov_; }  // game::CameraLens scale
    // The cut transition at each cut to the next shot (docs/formats/
    // cameras.md, "Cut transition"): its progress, 0 on the cut's frame to 1
    // a second later; -1: none.
    float cutTransition() const { return transition_; }

private:
    void show(const assets::IntroKey& key);

    assets::IntroCamera camera_;
    size_t shot_ = 0;
    float u_ = 0;           // key parameter: key index + fraction
    float clock_ = 0;       // seconds into the shot's delay
    float cutTimer_ = 0;    // the transition's seconds left
    float transition_ = -1;  // its progress (-1: none)
    bool done_ = false;
    core::Vec3 position_;
    float rotation_[4] = {1, 0, 0, 0};  // w, x, y, z
    float fov_ = 1;
};

class PreStartCamera {
public:
    // The sweep's ends: 4 m ahead of the grid's front row, at its two
    // sides, 65 cm above the ground (`ground` may be null).
    PreStartCamera(const std::vector<assets::GridPoint>& grid, const physics::CollisionMesh* ground);

    // `target`: what it looks at (the player's car, 50 cm up).
    void update(float seconds, core::Vec3 target);
    bool done() const { return s_ > 1.0f; }  // the sweep has crossed the grid

    core::Vec3 position() const { return position_; }
    core::Mat4 viewMatrix() const;
    static constexpr float kFovScale = 0.5f;

private:
    core::Vec3 from_, to_, position_;
    float s_ = 0;  // 0..1 across
    float heading_ = 0, pitch_ = 0;
};

} // namespace game
