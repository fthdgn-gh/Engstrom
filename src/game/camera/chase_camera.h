#pragma once

// The game's chase camera (camera modes 0-2): it trails the car
// at an offset in the car's frame, follows it with a lag, and pulls in front
// of any wall between the car and itself, so it never shows
// the track from outside. CHANGE_CAMERA steps through the views and
// REAR_VIEW looks back. Docs: docs/formats/cameras.md, "Chase camera".
//
// Units: centimetres, track space; angles in radians.

#include "core/math.h"
#include "game/camera/camera_shake.h"

#include <algorithm>

namespace physics {
class CollisionMesh;
}

namespace game {

class ChaseCamera {
public:
    // The trailing distances (modes 0, 1, 2) and the in-car view (mode 6,
    // docs/formats/cameras.md "In-car view"). CHANGE_CAMERA cycles Near, Far,
    // InCar; Farthest is not on the cycle.
    enum class View { Near = 0, Far = 1, Farthest = 2, InCar = 6 };

    struct Inputs {
        float pan = 0.0f;       // DRIVER_CAMERA_PAN, -1..1
        bool rearView = false;  // REAR_VIEW held
        // The car's: firing its nitro, its speed along its
        // nose (m/s), and its wheels' slip: the largest spin, slide and
        // lateral share of the four.
        bool nitro = false;
        float forwardSpeed = 0.0f;
        float slip = 0.0f;  // the three maxima added
        // For the in-car view's lean: the car's acceleration along its nose
        // (m/s^2) and its roll rate (rad/s, its local angular velocity's z).
        float acceleration = 0.0f, rollRate = 0.0f;
        // The car's crash value (50 after a crash that dented it, running
        // down; 0 with no body contact): the camera jolts while it lasts.
        float crash = 0.0f;
    };

    // `car`: the car's placement (model frame to track, cm); `speed` m/s.
    // `walls` may be null (no wall test).
    void update(const core::Mat4& car, float speed, float seconds, const Inputs& in,
                const physics::CollisionMesh* walls);

    void setView(View v);
    View view() const { return view_; }
    void nextView();                                     // CHANGE_CAMERA: Near, Far, InCar
    bool inCar() const { return view_ == View::InCar; }  // its own car is not drawn then
    void snap() { snap_ = true; }                        // jump to the target offset on the next update

    core::Vec3 position() const { return position_; }
    float heading() const { return heading_; }  // 0 looks along +z, positive towards -x
    float pitch() const { return pitch_; }      // < 0 looks down
    core::Mat4 viewMatrix() const;

    // The game's widescreen option: the camera sits 70 cm
    // nearer (50 looking back), and the zoom's excess shrinks each frame.
    void setWidescreen(bool on) { widescreen_ = on; }
    // Split screen's offsets and pitch (docs/formats/split-screen.md, "Views").
    void setSplit(bool on) { split_ = on; }
    // The lens scale for game::CameraLens: 1 at rest, wider
    // with speed (to 1.5) and with nitro (towards 1.8).
    float lensScale() const { return rearView_ ? std::min(zoom_, 1.3f) : zoom_; }
    // The motion blur's amounts for the frame: at the screen's
    // edges (with speed; 1 with nitro) and at its centre (nitro only).
    float blurEdge() const { return blur_; }
    float blurCentre() const { return nitro_ ? blur_ * 0.5f : 0.0f; }

private:
    void updateLens(const Inputs& in, float speed, float dt);  // the zoom and the blur
    // A crash's jolt, `scale` 1 (chase) or 1.6 (in-car), once a game frame (1/60 s).
    void crashJolt(float crash, float scale, float dt);
    float joltClock_ = 0;  // s since the last jolt

    bool widescreen_ = false, split_ = false;
    bool nitro_ = false;
    float zoom_ = 1.0f;  // the field of view's scale
    float blur_ = 0.0f;  // the eased blur amount
    CameraShake shake_;
    View view_ = View::Near;
    bool snap_ = true;
    bool rearView_ = false;
    float pan_ = 0.0f;   // the smoothed pan angle
    core::Vec3 offset_;  // the camera's current offset from the car
    core::Vec3 position_;
    float heading_ = 0.0f, pitch_ = 0.0f;
    // The in-car view: rigid on the car, its view built whole.
    void updateInCar(const core::Mat4& car, const Inputs& in, float dt);
    core::Vec3 lean_;  // pitch, yaw, roll, eased
    core::Mat4 inCarView_ = core::Mat4::identity();
};

} // namespace game
