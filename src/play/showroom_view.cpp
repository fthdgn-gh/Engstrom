#include "play/showroom_view.h"

#include "assets/track/atmosphere.h"
#include "core/log.h"
#include "scene/ui/view_lens.h"
#include "scene/view_atmosphere.h"

#include <algorithm>
#include <cmath>

namespace play {

namespace {

// docs/formats/career.md, "The car dealer". The game's angles turn the
// other way from core::Mat4's rotations (as the turntable's), so they are
// negated where they are used. Open: which way the game's camera turns.
constexpr float kStep = 1.0f / 60.0f;      // the game's per-frame steps run on this tick
constexpr float kSpin = 0.35f;             // a new car's turn (and the plinth's), rad a second
const core::Vec3 kPivot{0, 50, 0};         // cm: what the camera orbits
constexpr float kDistance = 425.0f;        // cm from it
constexpr float kGarageDistance = 500.0f;  // the workshop's
const core::Vec3 kStartEye{0, 70, 0};      // the .ui's camera, which glides to the orbit
const core::Vec3 kStartLook{650, 0, 0};

core::Mat4 scaling(float x, float y, float z) {
    core::Mat4 m = core::Mat4::identity();
    m.m[0] = x;
    m.m[5] = y;
    m.m[10] = z;
    return m;
}

float wrapPi(float a) {
    return std::remainder(a, 6.2831853f);
}

// Yaw and pitch of the direction from `a` to `b` (yaw about Y from +Z).
void anglesOf(const core::Vec3& a, const core::Vec3& b, float& yaw, float& pitch) {
    const core::Vec3 d{b.x - a.x, b.y - a.y, b.z - a.z};
    yaw = std::atan2(d.x, d.z);
    pitch = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z));
}

} // namespace

ShowroomView::ShowroomView(gfx::Device& device, const std::string& installDir, bool widescreen, Kind kind,
                           const std::string& car, const assets::CarLook& look)
    : device_(device), widescreen_(widescreen), kind_(kind), files_(installDir) {
    for (const char* archive : {"ui.dat", "textures.dat", "cartextures.dat", "mesh.dat", "models.dat"}) {
        files_.mount(archive);
    }
    const bool garage = kind == Kind::Garage;
    const char* scene = kind == Kind::New    ? "showroom2"
                        : kind == Kind::Used ? "showroom3"
                        : garage             ? "don_garage1"
                                             : "scrapyard";
    const char* light = kind == Kind::New    ? "showroom"
                        : kind == Kind::Used ? "dealer"
                        : garage             ? "garage"
                                             : "scrapyard";
    try {
        room_ = std::make_unique<scene::PropModel>(device_, files_, scene);
        // The mirror: the room without its floor, plinth and trees (none in
        // the garage).
        if (!garage) {
            mirror_ = std::make_unique<scene::PropModel>(device_, files_, scene);
            for (const char* part : {"show_plinth", "resessft", "show_floor", "scrapfloor1", "ssb_tree"})
                mirror_->setHidden(part, true);
        }
        if (kind == Kind::New) {
            // The plinth turns with the car, about its own origin: drawn
            // apart from the room.
            plinth_ = std::make_unique<scene::PropModel>(device_, files_, scene);
            plinth_->setHidden("show_room1", true);
            plinth_->setHidden("show_floor", true);
            room_->setHidden("show_plinth", true);
            room_->setHidden("resessft", true);
            if (const auto at = plinth_->nodeTransform("show_plinth")) plinthAt_ = at->transformPoint({0, 0, 0});
        }
        shadow_ = std::make_unique<scene::PropModel>(device_, files_, "gen_shadow");
    } catch (const std::exception& e) {
        core::logWarning(std::string("showroom: ") + e.what());
    }
    installDir_ = installDir;
    carName_ = car;
    try {
        car_ = std::make_unique<scene::CarModel>(device_, installDir, car, nullptr, &look, true);
        car_->setLights(false, false, false);
        car_->setWheelPose(0, 0.0f, 0.0f, 0.0f);
        car_->setWheelPose(1, 0.0f, 0.0f, 0.0f);
    } catch (const std::exception& e) {
        core::logWarning(std::string("showroom: ") + e.what());
    }
    if (auto atm = files_.read(std::string("atmospheres\\") + light + ".atm")) {
        light_ = scene::viewAtmosphere(assets::AtmosphereFile(std::string(atm->begin(), atm->end())));
    } else {
        core::logWarning(std::string("showroom: no atmospheres\\") + light + ".atm");
    }
    // The camera: a new car seen from in front of it a little above; a
    // used one side on.
    if (kind == Kind::New) {
        yaw_ = 0.0f;
        pitch_ = -0.2f;
    } else {
        yaw_ = -1.57f;
        pitch_ = -0.12f;
    }
    eye_ = kStartEye;
    anglesOf(kStartEye, kStartLook, lookYaw_, lookPitch_);
    if (garage) {
        // The workshop's first pose: from a point off the car's (Open: the
        // game takes it from a car model field, read as its origin here).
        const core::Vec3 at{50, 50, 50};
        eye_ = {at.x - 233.37f, at.y + 115.84f, at.z + 493.664f};
        anglesOf(eye_, at, lookYaw_, lookPitch_);
    }
}

ShowroomView::~ShowroomView() = default;

void ShowroomView::setLook(const assets::CarLook& look) {
    try {
        auto car = std::make_unique<scene::CarModel>(device_, installDir_, carName_, nullptr, &look, true);
        car->setLights(false, false, false);
        car->setWheelPose(0, 0.0f, 0.0f, 0.0f);
        car->setWheelPose(1, 0.0f, 0.0f, 0.0f);
        car->setPlacement(core::Mat4::rotationY(-spin_));
        car_ = std::move(car);
    } catch (const std::exception& e) {
        core::logWarning(std::string("showroom: ") + e.what());
    }
}

void ShowroomView::holdOrbit(float pitch, float yaw) {
    held_ = true;
    pitch_ = pitch;
    yaw_ = wrapPi(yaw);
    yawSpeed_ = 0;
}

core::Vec3 ShowroomView::orbitEye() const {
    const core::Mat4 turn = core::Mat4::rotationY(-yaw_) * core::Mat4::rotationX(-pitch_);
    const core::Vec3 off = turn.transformPoint({0, 0, kind_ == Kind::Garage ? -kGarageDistance : -kDistance});
    return {kPivot.x + off.x, kPivot.y + off.y, kPivot.z + off.z};
}

void ShowroomView::tick() {
    // A new car (and its plinth) turns; a used one stays, the camera orbits
    // it (-0.1 rad a second, the speed at most 0.2 a step, x0.85 a step).
    if (kind_ == Kind::New) {
        spin_ = wrapPi(spin_ + kSpin * kStep);
    } else if (!held_) {
        yawSpeed_ = std::clamp(kStep * -0.1f, -0.2f, 0.2f);
        yaw_ = wrapPi(yaw_ + yawSpeed_);
        yawSpeed_ *= 0.85f;
        pitch_ = std::clamp(pitch_, -0.628f, -0.1f);
    }
    if (kind_ == Kind::New) yaw_ = std::clamp(yaw_, -0.5f, 0.5f);
    // The view glides to the orbit's camera, 0.1 of the gap a step, and
    // turns to look at the pivot the same way.
    const core::Vec3 to = orbitEye();
    eye_ = {eye_.x + (to.x - eye_.x) * 0.1f, eye_.y + (to.y - eye_.y) * 0.1f, eye_.z + (to.z - eye_.z) * 0.1f};
    float wantYaw = 0, wantPitch = 0;
    anglesOf(to, kPivot, wantYaw, wantPitch);
    lookYaw_ = wrapPi(lookYaw_ + wrapPi(wantYaw - lookYaw_) * 0.1f);
    lookPitch_ = wrapPi(lookPitch_ + wrapPi(wantPitch - lookPitch_) * 0.1f);
}

void ShowroomView::step(float seconds) {
    pending_ += seconds;
    while (pending_ >= kStep) {
        tick();
        pending_ -= kStep;
    }
    if (car_) car_->setPlacement(core::Mat4::rotationY(-spin_));
}

void ShowroomView::draw(gfx::Device& device, const scene::UiScreen::ViewRect& r) const {
    if (r.screenWidth <= 0.0f || r.screenHeight <= 0.0f) return;
    gfx::FrameParams view;
    const core::Vec3 look{eye_.x + std::sin(lookYaw_) * std::cos(lookPitch_), eye_.y + std::sin(lookPitch_),
                          eye_.z + std::cos(lookYaw_) * std::cos(lookPitch_)};
    view.view = core::Mat4::lookAt(eye_, look, {0, 1, 0});
    view.cameraPosition = eye_;
    const scene::ViewLens lens = scene::viewLens(1.0f, widescreen_);
    view.fovX = lens.horizontal;
    view.fovY = lens.vertical;
    view.zNear = 10.0f;
    view.zFar = 5000000.0f;
    view.hasAtmosphere = true;
    view.atmosphere = light_;
    const float rect[4] = {r.rect[0] / r.screenWidth, r.rect[1] / r.screenHeight, r.rect[2] / r.screenWidth,
                           r.rect[3] / r.screenHeight};
    device.beginView(view, rect);
    // In the game's order: the mirrored room, the mirrored car, the room,
    // the car, its shadow.
    const core::Mat4 mirror = scaling(1.0f, -1.0f, 1.0f);
    const core::Mat4 turn = core::Mat4::rotationY(-spin_);
    if (mirror_) mirror_->draw(device, mirror, nullptr, true);
    if (car_ && mirror_) car_->drawReflection(device, mirror);
    if (room_) room_->draw(device, core::Mat4::identity());
    if (plinth_) {
        const core::Mat4 about = core::Mat4::translation(plinthAt_) * turn *
                                 core::Mat4::translation({-plinthAt_.x, -plinthAt_.y, -plinthAt_.z});
        plinth_->draw(device, about);
    }
    if (car_) car_->draw(device);
    if (shadow_) shadow_->draw(device, turn);
    device.endView();
}

} // namespace play
