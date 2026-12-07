#include "game/camera/chase_camera.h"

#include "physics/collision_mesh.h"

#include <algorithm>
#include <cmath>

namespace game {

namespace {

constexpr float kPi = 3.14159265f;

// The offset behind the car per view, car frame, cm: one player's, split screen's.
constexpr core::Vec3 kOffsets[3] = {{0, 180, -530}, {0, 210, -630}, {0, 270, -830}};
constexpr core::Vec3 kSplitOffsets[3] = {{0, 170, -700}, {0, 200, -830}, {0, 220, -980}};
constexpr float kMinHeight = 0.7f;                             // the offset never drops below 70% of its height
constexpr float kFollow = 2.4f;                                // turn and distance follow rate
constexpr float kSlowSpeed = 10.0f;                            // m/s: below it the camera follows more slowly
constexpr float kPanRate = 3.0f;                               // pan smoothing and its return to centre, per second
constexpr float kWallReach = 1.1f;                             // the wall test looks 10% beyond the camera
constexpr float kWallLift = 150.0f;                            // cm the camera rises when pulled in all the way
constexpr float kWallTilt = -0.25f;                            // ... and how much more it looks down
constexpr float kPitch = -0.12f, kSplitPitch = -0.10f;         // one player; split screen
constexpr float kWideNearer = 70.0f, kWideNearerBack = 50.0f;  // cm, widescreen

float length(core::Vec3 v) {
    return std::sqrt(core::dot(v, v));
}

} // namespace

void ChaseCamera::setView(View v) {
    view_ = v;
    snap_ = true;
}

void ChaseCamera::nextView() {
    setView(view_ == View::Near ? View::Far : view_ == View::Far ? View::InCar : View::Near);
}

void ChaseCamera::updateInCar(const core::Mat4& car, const Inputs& in, float dt) {
    // docs/formats/cameras.md, "In-car view": the eye rigid on the car at
    // (0, 90, 90), or looking back from (0, 90, -85); the glance snaps a
    // quarter turn each way; a lean eases (3 a second) towards 0.005 rad per
    // m/s^2 of acceleration in pitch and 0.1 per rad/s of roll rate in roll,
    // each within -0.08..0.12; the shake as the chase camera's at 0.35, 1.2.
    constexpr core::Vec3 kEye{0, 90, 90}, kEyeBack{0, 90, -85};
    float heading = 0.0f;
    if (in.rearView) {
        heading = kPi;
    } else if (in.pan != 0.0f) {
        heading = in.pan < 0.0f ? kPi * 0.5f : -kPi * 0.5f;  // as the chase camera's pan: -stick
    }
    const core::Vec3 target{std::clamp(0.005f * in.acceleration, -0.08f, 0.12f), 0.0f,
                            std::clamp(0.1f * in.rollRate, -0.08f, 0.12f)};
    lean_ = lean_ + (target - lean_) * std::min(1.0f, 3.0f * dt);
    const float yaw = heading + shake_.yaw(), pitch = lean_.x + shake_.pitch(), roll = lean_.z;
    // The camera in the car's frame: turned (heading positive towards -x),
    // then tilted up by the pitch and rolled; then the car's placement.
    const float ch = std::cos(yaw), sh = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
    const float cr = std::cos(roll), sr = std::sin(roll);
    const core::Vec3 forward{-sh * cp, sp, ch * cp};
    const core::Vec3 right0{ch, 0.0f, sh};  // level, at right angles to the heading
    const core::Vec3 up0 = core::cross(forward, right0);
    const core::Vec3 right = right0 * cr + up0 * sr, up = up0 * cr - right0 * sr;
    const core::Vec3 eye = car.transformPoint(in.rearView ? kEyeBack : kEye);
    const auto toWorld = [&](core::Vec3 v) {
        return core::Vec3{car.m[0] * v.x + car.m[1] * v.y + car.m[2] * v.z,
                          car.m[4] * v.x + car.m[5] * v.y + car.m[6] * v.z,
                          car.m[8] * v.x + car.m[9] * v.y + car.m[10] * v.z};
    };
    const core::Vec3 f = core::normalize(toWorld(forward)), r = core::normalize(toWorld(right)),
                     u = core::normalize(toWorld(up));
    inCarView_ = {{r.x, r.y, r.z, -core::dot(r, eye), u.x, u.y, u.z, -core::dot(u, eye), f.x, f.y, f.z,
                   -core::dot(f, eye), 0, 0, 0, 1}};
    position_ = eye;
    heading_ = -std::atan2(f.x, f.z);
    pitch_ = std::asin(std::clamp(f.y, -1.0f, 1.0f));
}

void ChaseCamera::update(const core::Mat4& car, float speed, float seconds, const Inputs& in,
                         const physics::CollisionMesh* walls) {
    const float dt = std::max(seconds, 0.0f);
    if (view_ == View::InCar) {
        nitro_ = in.nitro;
        rearView_ = in.rearView;
        updateLens(in, speed, dt);
        CameraShake::Car shake{in.slip, in.nitro, speed};
        shake.p = 0.35f;
        shake.q = 1.2f;
        shake_.update(shake, dt);
        updateInCar(car, in, dt);
        crashJolt(in.crash, 1.6f, dt);
        return;
    }

    // The pan eases towards the stick and, with the stick centred, also
    // returns to the middle at a steady rate.
    const float panTarget = -in.pan;
    pan_ += kPanRate * dt * (panTarget - pan_);
    if (panTarget == 0.0f) {
        const float back = kPanRate * dt;
        pan_ = pan_ > 0.0f ? std::max(pan_ - back, 0.0f) : std::min(pan_ + back, 0.0f);
    }

    // Looking back flips the offset to the front and places the camera anew.
    // The zoom (last frame's) shortens the distance by (2 + z) / 3z, and
    // in widescreen the camera sits 70 cm nearer (50 looking back).
    nitro_ = in.nitro;
    if (in.rearView != rearView_) {
        rearView_ = in.rearView;
        snap_ = true;
    }
    core::Vec3 local = (split_ ? kSplitOffsets : kOffsets)[int(view_)];
    const float z = lensScale();
    local.z = local.z * (2.0f + z) / (3.0f * z);
    if (widescreen_) local.z += rearView_ ? kWideNearerBack : kWideNearer;
    if (rearView_) local.z = -local.z;

    // The target offset: the car's frame applied, kept above 70% of its height.
    const core::Vec3 car0{car.m[3], car.m[7], car.m[11]};
    core::Vec3 target{car.m[0] * local.x + car.m[1] * local.y + car.m[2] * local.z,
                      car.m[4] * local.x + car.m[5] * local.y + car.m[6] * local.z,
                      car.m[8] * local.x + car.m[9] * local.y + car.m[10] * local.z};
    target.y = std::max(target.y, local.y * kMinHeight);

    if (snap_) {
        offset_ = target;
        snap_ = false;
    } else {
        // Slower below 10 m/s: half the rate at a standstill.
        const float k = speed < kSlowSpeed ? std::clamp(speed * 0.1f, 0.5f, 1.0f) : 1.0f;
        offset_.y += 2.0f * k * dt * (target.y - offset_.y);
        // Turn the horizontal offset towards the target's direction (plus the pan) ...
        float aim = std::atan2(target.x, target.z);
        aim += rearView_ ? pan_ : -pan_;
        float turn = std::atan2(offset_.x, offset_.z) - aim;
        if (turn > kPi) turn -= 2.0f * kPi;
        if (turn < -kPi) turn += 2.0f * kPi;
        const float a = turn * k * dt * kFollow;
        const float c = std::cos(a), s = std::sin(a);
        offset_ = {c * offset_.x - s * offset_.z, offset_.y, c * offset_.z + s * offset_.x};
        // ... and its length towards the target's.
        const float now = length(offset_);
        const float wanted = now + (length(target) - now) * k * dt * kFollow;
        offset_ = core::normalize(offset_) * wanted;
    }

    heading_ = std::atan2(offset_.x, -offset_.z);  // facing the car
    pitch_ = split_ ? kSplitPitch : kPitch;
    position_ = car0 + offset_;

    // A wall between the car and a point 10% beyond the camera pulls the
    // camera in front of it, lifts it and tilts it down by how far it moved.
    if (walls) {
        const core::Vec3 far = car0 + offset_ * kWallReach;
        const float o[3] = {car0.x, car0.y, car0.z}, e[3] = {far.x, far.y, far.z};
        physics::RayHit hit;
        if (walls->raycastWalls(o, e, hit)) {
            const core::Vec3 pulledIn =
                (core::Vec3{hit.point[0], hit.point[1], hit.point[2]} - car0) * (1.0f / kWallReach);
            const float pulled = 1.0f - length(pulledIn) / std::max(length(target), 1.0f);
            position_ = {car0.x + pulledIn.x, car0.y + offset_.y + pulled * kWallLift, car0.z + pulledIn.z};
            pitch_ += pulled * kWallTilt;
        }
    }

    updateLens(in, speed, dt);
    shake_.update({in.slip, in.nitro, speed}, dt);
    crashJolt(in.crash, 1.0f, dt);
}

void ChaseCamera::crashJolt(float crash, float scale, float dt) {
    // docs/formats/cameras.md, "Zoom, shake and blur": while the crash value
    // lasts, every game frame a new tilt of 0.01 x it x the scale (at most
    // 0.01 x the scale), reached in 0.04 x it x the scale (at most 0.1 x
    // the scale). At once on the first frame of a crash.
    constexpr float kFrame = 1.0f / 60.0f;
    if (crash == 0.0f) {
        joltClock_ = kFrame;
        return;
    }
    joltClock_ += dt;
    if (joltClock_ < kFrame) return;
    joltClock_ = std::fmod(joltClock_, kFrame);
    shake_.jolt(std::min(0.01f * crash * scale, 0.01f * scale), std::min(0.04f * crash * scale, 0.1f * scale));
}

void ChaseCamera::updateLens(const Inputs& in, float speed, float dt) {
    // The zoom: towards 1.8 with nitro (at 0.02), else 1 + 0.0093 x the
    // forward speed up to 1.5 (at 0.01), over a base of 1 that a hard shove
    // raises; a step of (target - zoom) x dt x
    // rate x 60. In widescreen the excess over 1 shrinks 2.5% a frame (at 60
    // a second here: the game's is per frame, so frame-rate dependent).
    // A shove of more than 10 m/s^2 widens it first (to 1.35).
    float target = 1.0f, rate = 0.01f;
    if (in.nitro) {
        target = 1.8f;
        rate = 0.02f;
    } else {
        if (in.acceleration > 10.0f) target = std::min(in.acceleration * 0.8f + 1.0f, 1.35f);
        if (in.forwardSpeed > 0.0f) target = std::min(target + in.forwardSpeed * 0.0186428f * 0.5f, 1.5f);
    }
    const float step = (target - zoom_) * dt * rate * 60.0f;
    zoom_ = std::fabs(step) > std::fabs(target - zoom_) ? target : zoom_ + step;
    if (widescreen_ && zoom_ > 1.0f) zoom_ = (zoom_ - 1.0f) * std::pow(0.975f, dt * 60.0f) + 1.0f;

    // The motion blur's amount: the speed's share of 80 m/s,
    // or all of it with nitro, eased 3% a frame (taken at 60 a second).
    const float blurTarget = in.nitro ? 1.0f : std::clamp(speed * 0.0125f, 0.0f, 1.0f);
    blur_ += (blurTarget - blur_) * (1.0f - std::pow(0.97f, dt * 60.0f));
}

core::Mat4 ChaseCamera::viewMatrix() const {
    if (view_ == View::InCar) return inCarView_;
    // The game's heading turns the other way from x: 0 looks along +z, a
    // positive one towards -x (heading = atan2(x, -z) of the offset faces the car).
    // The shake tilts it (added to the heading and pitch).
    const float heading = heading_ + shake_.yaw(), pitch = pitch_ + shake_.pitch();
    const core::Vec3 forward{-std::sin(heading) * std::cos(pitch), std::sin(pitch),
                             std::cos(heading) * std::cos(pitch)};
    return core::Mat4::lookAt(position_, position_ + forward * 100.0f, {0, 1, 0});
}

} // namespace game
