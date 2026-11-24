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
    // The trailing distances (modes 0, 1, 2). CHANGE_CAMERA cycles Near, Far
    // and the game's mode 6 (an in-car view, not ported); Farthest is not on
    // the cycle.
    enum class View { Near = 0, Far = 1, Farthest = 2 };

    struct Inputs {
        float pan = 0.0f;       // DRIVER_CAMERA_PAN, -1..1
        bool rearView = false;  // REAR_VIEW held
        // The car's: firing its nitro, its speed along its
        // nose (m/s), and its wheels' slip: the largest spin, slide and
        // lateral share of the four.
        bool nitro = false;
        float forwardSpeed = 0.0f;
        float slip = 0.0f;  // the three maxima added
    };

    // `car`: the car's placement (model frame to track, cm); `speed` m/s.
    // `walls` may be null (no wall test).
    void update(const core::Mat4& car, float speed, float seconds, const Inputs& in,
                const physics::CollisionMesh* walls);

    void setView(View v);
    View view() const { return view_; }
    void nextView();               // CHANGE_CAMERA, without the in-car view
    void snap() { snap_ = true; }  // jump to the target offset on the next update

    core::Vec3 position() const { return position_; }
    float heading() const { return heading_; }  // 0 looks along +z, positive towards -x
    float pitch() const { return pitch_; }      // < 0 looks down
    core::Mat4 viewMatrix() const;

    // The game's widescreen option: the camera sits 70 cm
    // nearer (50 looking back), and the zoom's excess shrinks each frame.
    void setWidescreen(bool on) { widescreen_ = on; }
    // The lens scale for game::CameraLens: 1 at rest, wider
    // with speed (to 1.5) and with nitro (towards 1.8).
    float lensScale() const { return rearView_ ? std::min(zoom_, 1.3f) : zoom_; }
    // The motion blur's amounts for the frame: at the screen's
    // edges (with speed; 1 with nitro) and at its centre (nitro only).
    float blurEdge() const { return blur_; }
    float blurCentre() const { return nitro_ ? blur_ * 0.5f : 0.0f; }

private:
    void updateLens(const Inputs& in, float speed, float dt);  // the zoom and the blur

    bool widescreen_ = false;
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
};

} // namespace game
