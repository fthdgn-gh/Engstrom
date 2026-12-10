#pragma once

// The TV shots after the player's finish (the camera director
// and camera modes 11, 12, 5, 13): the near chase view is held 5 s, then
// every 3-8 s a random shot of the player's car: a trackside camera ahead
// on the line (11), a camera sliding along the line beside it (12), the
// bumper view (5), a camera low on the road the cars drive over (13).
// CHANGE_CAMERA ends it. Docs: docs/formats/cameras.md, "TV shots".
//
// Units: centimetres, track space; angles in radians (heading 0 looks along
// +z, positive towards -x, as game::ChaseCamera).

#include "core/math.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace physics {
class CollisionMesh;
}

namespace game {

class RouteLine;

class TvCamera {
public:
    struct Inputs {
        core::Mat4 car = core::Mat4::identity();  // the followed car's placement
        core::Vec3 velocity;                      // its world velocity, m/s
        float forwardSpeed = 0;                   // m/s along its nose
        float lineDistance = 0;                   // where it is along `line`, cm
        const RouteLine* line = nullptr;          // the racing line (FAST)
        const physics::CollisionMesh* walls = nullptr;
        std::vector<core::Vec3> others;  // every car's point, in the race's order
        // The cars in a slipstream pair with it (the one it is in the
        // slipstream of, the one in its slipstream): the shots frame them too.
        std::vector<core::Vec3> partners;
        bool chased = false;     // a car is in the followed car's slipstream (mode 5 looks back)
        float chaseLens = 1.0f;  // the chase camera's zoom (mode 5 takes it)
    };

    // The player finished: the director starts (near chase for 5 s).
    void start();
    // A camera press: back to the chase camera for good.
    void stop() {
        active_ = false;
        mode_ = 0;
        progress_ = 1.0f;
        picking_ = false;
    }
    bool active() const { return active_; }
    // A new shot at the next update, without the near chase first (the
    // replay's first frame).
    void cut() {
        active_ = true;
        shotTime_ = 0;
        shotLength_ = 0;
        picking_ = true;  // at once, without the cut transition
    }
    // A replay's start, the attract demo's too: the director restarted on the
    // trackside camera ahead on the line (mode 11) for up to 9999 s, placed
    // and cut to on the first frame (docs/formats/cameras.md, "Replays").
    void restart() {
        active_ = true;
        mode_ = 11;
        shotTime_ = 0;
        shotLength_ = 9999.0f;
        picking_ = false;
        progress_ = 1.0f;
        place_ = true;
    }
    // The replay's NEXT CAR (mode 8): the eye stays where the view was
    // (`eye`, its `lens`) and looks at the new car for a frame; then the cut
    // transition to a new shot.
    void hold(core::Vec3 eye, float lens) {
        active_ = true;
        mode_ = 8;
        eye_ = eye;
        lens_ = lens;
        shotTime_ = 0;
        shotLength_ = 0;
        picking_ = false;
        holdTick_ = true;
    }
    // The shot shown: 0 the chase camera (the caller's), else 5, 8, 11, 12, 13.
    int mode() const { return mode_; }

    void update(const Inputs& in, float seconds);

    core::Vec3 position() const { return eye_; }
    core::Mat4 viewMatrix() const;
    float lensScale() const { return lens_; }
    // The road shot (13) with a car right over the camera: the view is
    // black (the HUD's black quad).
    bool black() const { return black_; }
    // The cut transition (docs/formats/cameras.md, "Cut transition"): its
    // progress 0..1 over 0.5 s from the frame the shot ran out; -1: none.
    float cutTransition() const { return progress_ < 1.0f ? progress_ : -1.0f; }

private:
    struct Random {  // the MSVC runtime's rand(), with srand
        uint32_t seed = 1;
        int next() {
            seed = seed * 0x343fdu + 0x269ec3u;
            return int((seed >> 16) & 0x7fff);
        }
        float unit() { return float(next()) / 32767.0f; }
    };

    void pick(const Inputs& in);
    // Where the shots look: the car, or the middle of its slipstream pair,
    // a change eased in over 2 s.
    void updateLook(const Inputs& in, float dt);
    core::Vec3 lookPoint(const Inputs& in) const;
    core::Vec3 lookFrom_, lookTo_, lookShown_;
    size_t lookCount_ = 0;
    float lookEase_ = 0;  // 1 -> 0
    bool black_ = false;
    void placeTrackside(const Inputs& in);  // mode 11
    void placeTracking(const Inputs& in);   // mode 12
    void placeRoad(const Inputs& in);       // mode 13
    void trackside(const Inputs& in, float dt);
    void tracking(const Inputs& in, float dt);
    void road(const Inputs& in, float dt);
    void bumper(const Inputs& in);
    void snapLook(core::Vec3 target);
    void smoothLook(core::Vec3 target, float dt);
    float lift(const Inputs& in, float dt) const;  // away from cars too close
    bool wallBetween(const Inputs& in, core::Vec3 a, core::Vec3 b, core::Vec3* hit = nullptr) const;
    float autoZoom(float distance) const;

    bool active_ = false;
    int mode_ = 0;
    uint32_t counter_ = 0;  // frames: reseeds the random each tick
    float shotTime_ = 0, shotLength_ = 5.0f;
    float progress_ = 1.0f;  // the cut transition's (1: none)
    bool picking_ = false;   // the shot ran out last tick: pick the next now
    bool place_ = false;     // restart(): mode 11 placed on the next update
    bool holdTick_ = false;  // the hold's first tick runs no time (the director's tick(0))
    bool firstShot_ = true;  // the first after the finish (mode 13 faces the car)
    Random random_;

    core::Vec3 eye_;
    float heading_ = 0, pitch_ = 0, roll_ = 0;
    float vPitch_ = 0, vHeading_ = 0, vRoll_ = 0;  // the smoothed pan's momentum
    float lens_ = 1.0f;

    // The shots' own state (e0, e4, e8, ec, f0).
    float e0_ = 0, e4_ = 0, e8_ = 0, ec_ = 0, f0_ = 0;
    bool blend_ = false;  // mode 12: blend the eye (not on the cut frame)
};

} // namespace game
