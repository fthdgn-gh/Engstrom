#pragma once

// The race's driving camera. The game's chase camera (camera modes 0-2) trails the car
// at an offset in the car's frame, follows it with a lag, and pulls in front
// of any wall between the car and itself, so it never shows
// the track from outside. CHANGE_CAMERA steps through the views and
// REAR_VIEW looks back. Docs: docs/formats/cameras.md, "Chase camera"; a
// mod's added views: docs/port/camera-views.md.
//
// Units: centimetres, track space; angles in radians.

#include "core/math.h"
#include "game/camera/camera_shake.h"
#include "game/camera/race_views.h"

#include <algorithm>
#include <string_view>

namespace physics {
class CollisionMesh;
}

namespace game {

class ChaseCamera {
public:
    // The game's trailing views (modes 0, 1), which the race itself goes to.
    enum class View { Near, Far };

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
        std::string_view car;  // its id, lower case: a view may have a place of its own on it
    };

    // `car`: the car's placement (model frame to track, cm); `speed` m/s.
    // `walls` may be null (no wall test).
    void update(const core::Mat4& car, float speed, float seconds, const Inputs& in,
                const physics::CollisionMesh* walls);

    void setView(View v);
    void nextView();  // CHANGE_CAMERA: the next of the views
    const RaceView& view() const { return views_.cycle[current_]; }
    bool isNear() const { return view().id == "near"; }
    // Its own car is not drawn: nor when a view on the car looks back, through it.
    bool hidesCar() const { return !view().showsCar || (view().onCar && rearView_); }
    // The views to step through and the field of view: a mod's too.
    void setViews(RaceViews views);
    void snap() { snap_ = true; }  // jump to the target offset on the next update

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
    // ... with a mod's field of view: what the picture is drawn with.
    float drawnLensScale() const { return views_.withFieldOfView(lensScale()); }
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
    RaceViews views_ = RaceViews::standard();
    size_t current_ = 0;  // in views_.cycle
    bool snap_ = true;
    bool rearView_ = false;
    float pan_ = 0.0f;   // the smoothed pan angle
    core::Vec3 offset_;  // the camera's current offset from the car
    core::Vec3 position_;
    float heading_ = 0.0f, pitch_ = 0.0f;
    // The views on the car (the in-car view): rigid, the view built whole.
    void updateOnCar(const core::Mat4& car, const Inputs& in, float dt);
    core::Vec3 lean_;  // pitch, yaw, roll, eased
    core::Mat4 onCarView_ = core::Mat4::identity();
};

} // namespace game
