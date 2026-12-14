#include "play/showroom_view.h"

#include "game/race/damage_shape.h"

#include "assets/track/atmosphere.h"
#include "core/log.h"
#include "scene/environment.h"
#include "scene/ui/view_lens.h"
#include "scene/view_atmosphere.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <vector>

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

float stickX = 0, stickY = 0;  // the right stick this frame (setStick)
constexpr float kPi = 3.14159265f;
float dragYaw = 0, dragPitch = 0;  // a finger's turn not yet taken (drag)
struct Drawn {
    float rect[4] = {0, 0, 0, 0};
    std::chrono::steady_clock::time_point at;
};
std::vector<Drawn> drawnViews;  // where views were drawn lately (turnableAt)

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
    const bool dyno = kind == Kind::Dyno;
    const bool garage = kind == Kind::Garage || dyno;  // the dynamometer orbits as the garage
    const char* scene = kind == Kind::New    ? "showroom2"
                        : kind == Kind::Used ? "showroom3"
                        : dyno               ? "rollingarage"
                        : garage             ? "don_garage1"
                                             : "scrapyard";
    const char* light = kind == Kind::New    ? "showroom"
                        : kind == Kind::Used ? "dealer"
                        : dyno               ? "rolling"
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
        neon_ = std::make_unique<scene::PropModel>(device_, files_, "gen_neon");
    } catch (const std::exception& e) {
        core::logWarning(std::string("showroom: ") + e.what());
    }
    installDir_ = installDir;
    carName_ = car;
    own_ = scene::CarModel::readAhead(installDir, car, true);
    try {
        car_ = std::make_unique<scene::CarModel>(device_, installDir, car, nullptr, &look, true, own_);
        neonOn_ = look.neon;
        std::copy(look.neonColour, look.neonColour + 3, neonColour_);
        car_->setLights(false, false, false);
        car_->setWheelPose(0, 0.0f, 0.0f, 0.0f);
        car_->setWheelPose(1, 0.0f, 0.0f, 0.0f);
    } catch (const std::exception& e) {
        core::logWarning(std::string("showroom: ") + e.what());
    }
    if (auto atm = files_.read(std::string("atmospheres\\") + light + ".atm")) {
        const assets::AtmosphereFile file(std::string(atm->begin(), atm->end()));
        light_ = scene::viewAtmosphere(file);
        environment_ = scene::sceneEnvironment(device_, installDir_, file);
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
    if (dyno) {
        // The dynamometer's .ui camera (-400, 120, 0) looking at the pivot;
        // its rollers, one turned about.
        eye_ = {-400.0f, 120.0f, 0.0f};
        anglesOf(eye_, kPivot, lookYaw_, lookPitch_);
        for (auto& r : rollers_) {
            try {
                r = std::make_unique<scene::PropModel>(device_, files_, "ROLLING_ROAD");
            } catch (const std::exception& e) {
                core::logWarning(std::string("dynamometer: ") + e.what());
            }
        }
    } else if (garage) {
        // The workshop's first pose: from a point off the car's (Open: the
        // game takes it from a car model field, read as its origin here).
        const core::Vec3 at{50, 50, 50};
        eye_ = {at.x - 233.37f, at.y + 115.84f, at.z + 493.664f};
        anglesOf(eye_, at, lookYaw_, lookPitch_);
    }
}

void ShowroomView::showDamage(const std::array<float, 256>& cells) {
    if (!car_) return;
    // The damage's cells from the race car's own model, as a race sets them.
    core::GameFiles files(installDir_);
    for (const std::string& archive : {std::string("scripts.dat"), std::string("mesh.dat"), std::string("carmesh.dat"),
                                       "cars/" + carName_ + ".dat"}) {
        files.mount(archive);
    }
    game::CarDamage damage;
    damage.setShape(game::loadDamageShape(files, carName_));
    damage.replaySaved(cells);
    car_->enableDents(game::dentCell);
    for (const game::Dent& d : damage.takeDents()) car_->dent(d.cell, d.direction, d.amount, d.total);
    car_->flushDents();
}

ShowroomView::~ShowroomView() {
    if (environment_) device_.destroyTexture(environment_);
}

core::Mat4 ShowroomView::fitted(const scene::PropModel& mesh) const {
    // docs/formats/effects.md, "Car shadow and neon": the mesh's x scaled to
    // 1.25 x the car's width, its z to the car's length.
    if (!car_) return core::Mat4::identity();
    const core::Vec3 c0 = car_->modelBoundsMin(), c1 = car_->modelBoundsMax();
    const core::Vec3 m0 = mesh.boundsMin(), m1 = mesh.boundsMax();
    const float sx = m1.x > m0.x ? 1.25f * (c1.x - c0.x) / (m1.x - m0.x) : 1.0f;
    const float sz = m1.z > m0.z ? (c1.z - c0.z) / (m1.z - m0.z) : 1.0f;
    return scaling(sx, 1.0f, sz);
}

void ShowroomView::setLook(const assets::CarLook& look) {
    const auto started = std::chrono::steady_clock::now();
    try {
        // The model it replaces hands over what stays the same.
        auto car =
            std::make_unique<scene::CarModel>(device_, installDir_, carName_, nullptr, &look, true, own_, car_.get());
        neonOn_ = look.neon;
        std::copy(look.neonColour, look.neonColour + 3, neonColour_);
        car->setLights(false, false, false);
        car->setWheelPose(0, 0.0f, 0.0f, 0.0f);
        car->setWheelPose(1, 0.0f, 0.0f, 0.0f);
        car->setPlacement(core::Mat4::rotationY(-spin_));
        car_ = std::move(car);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
        core::logDiagnostic("showroom: the car rebuilt for its look in " + std::to_string(ms) + " ms");
    } catch (const std::exception& e) {
        core::logWarning(std::string("showroom: ") + e.what());
    }
}

void ShowroomView::setStick(float x, float y) {
    stickX = x;
    stickY = y;
}

void ShowroomView::drag(float across, float down) {
    // (Half of it here: the step the drag is taken on also moves the orbit
    // by the speed it leaves.)
    dragYaw += across * kPi * 0.5f, dragPitch += down * kPi * 0.5f;
}

bool ShowroomView::turnableAt(float x, float y) {
    const auto now = std::chrono::steady_clock::now();
    for (const Drawn& d : drawnViews) {
        if (now - d.at > std::chrono::milliseconds(200)) continue;
        if (x >= d.rect[0] && x < d.rect[0] + d.rect[2] && y >= d.rect[1] && y < d.rect[1] + d.rect[3]) return true;
    }
    return false;
}

void ShowroomView::holdOrbit(float pitch, float yaw) {
    held_ = true;
    pitch_ = pitch;
    yaw_ = wrapPi(yaw);
    yawSpeed_ = 0;
}

core::Vec3 ShowroomView::orbitEye() const {
    const core::Mat4 turn = core::Mat4::rotationY(-yaw_) * core::Mat4::rotationX(-pitch_);
    const bool garage = kind_ == Kind::Garage || kind_ == Kind::Dyno;
    const core::Vec3 off = turn.transformPoint({0, 0, garage ? -kGarageDistance : -kDistance});
    return {kPivot.x + off.x, kPivot.y + off.y, kPivot.z + off.z};
}

void ShowroomView::tick() {
    // A new car (and its plinth) turns; a used one stays, the camera orbits
    // it (-0.1 rad a second, the speed at most 0.2 a step, x0.85 a step).
    // docs/formats/career.md, "The car dealer": the right stick turns the
    // orbit (dt x 0.2 a frame into its speeds); 5 s after it the orbit's
    // own turning comes back (-0.1 rad a second; none for a new car, which
    // turns on its plinth instead); the speeds held to 0.2 and x 0.85 a
    // frame; the pitch kept within -0.628..-0.1 (a new car's yaw within
    // +-0.5). Held (stylingmenu): the angles set, no stick, no turning.
    if (kind_ == Kind::New) spin_ = wrapPi(spin_ + kSpin * kStep);
    const bool dragged = dragYaw != 0.0f || dragPitch != 0.0f;
    if (!held_ && dragged) {
        // A finger's turn: the orbit follows it, and keeps its speed to ease out.
        yaw_ = wrapPi(yaw_ - dragYaw);
        pitch_ = wrapPi(pitch_ - dragPitch);
        yawSpeed_ = -dragYaw, pitchSpeed_ = dragPitch;
    }
    dragYaw = dragPitch = 0;
    if (!held_) {
        yawSpeed_ += stickX * kStep * 0.2f;
        pitchSpeed_ += stickY * kStep * 0.2f;
        if (stickX != 0.0f || stickY != 0.0f || dragged) {
            idle_ = 5.0f;
        } else if (idle_ <= 0.0f) {
            yawSpeed_ = kStep * (kind_ == Kind::New ? 0.0f : -0.1f);
        } else {
            idle_ = std::max(0.0f, idle_ - kStep);
        }
        yawSpeed_ = std::clamp(yawSpeed_, -0.2f, 0.2f);
        pitchSpeed_ = std::clamp(pitchSpeed_, -0.2f, 0.2f);
        yaw_ = wrapPi(yaw_ + yawSpeed_);
        pitch_ = wrapPi(pitch_ - pitchSpeed_);
        yawSpeed_ *= 0.85f;
        pitchSpeed_ *= 0.85f;
    }
    pitch_ = std::clamp(pitch_, -0.628f, -0.1f);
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
    if (car_ && kind_ != Kind::Dyno) car_->setPlacement(core::Mat4::rotationY(-spin_));
}

void ShowroomView::pose(const physics::Vehicle& vehicle, float seconds) {
    if (!car_) return;
    car_->setPlacement(vehicle.placement());
    // The rollers under the axles (the first turned about), at the front
    // and rear wheels' z. Open: the game takes off a length of the car's
    // (one of its dynamics values) from each; the port puts them under the wheels.
    if (vehicle.wheelCount() >= 3) {
        rollerAt_[0] = {0.0f, -3.0f, vehicle.wheelInfo(0).centre.z};
        rollerAt_[1] = {0.0f, -3.0f, vehicle.wheelInfo(2).centre.z};
    }
    // Each 1/60 s frame the wheels roll with their spin and the rollers turn
    // 0.0175 x a wheel's spin (Open: which wheel the game reads; the port:
    // the first), the front ones back, the rear ones forward.
    poseTime_ += seconds;
    while (poseTime_ >= kStep) {
        poseTime_ -= kStep;
        for (int w = 0; w < vehicle.wheelCount() && w < 4; ++w)
            wheelRoll_[size_t(w)] += vehicle.wheelInfo(w).spin * kStep;
        if (vehicle.wheelCount() > 0) rollerTurn_ += 0.0175f * vehicle.wheelInfo(0).spin;
    }
    for (int w = 0; w < vehicle.wheelCount() && w < 4; ++w) {
        const physics::Vehicle::WheelInfo& info = vehicle.wheelInfo(w);
        car_->setWheelPose(w, info.lift, info.steer, wheelRoll_[size_t(w)]);
    }
    for (auto& r : rollers_) {
        if (!r) continue;
        r->setSpin("ROLLINGFRONT", -rollerTurn_);
        r->setSpin("ROLLINGREAR", rollerTurn_);
    }
}

void ShowroomView::draw(gfx::Device& device, const scene::UiScreen::ViewRect& r) const {
    if (r.screenWidth <= 0.0f || r.screenHeight <= 0.0f) return;
    {
        const auto now = std::chrono::steady_clock::now();
        drawnViews.erase(std::remove_if(drawnViews.begin(), drawnViews.end(),
                                        [&](const Drawn& d) { return now - d.at > std::chrono::seconds(1); }),
                         drawnViews.end());
        const auto same = std::find_if(drawnViews.begin(), drawnViews.end(),
                                       [&](const Drawn& d) { return std::equal(r.rect, r.rect + 4, d.rect); });
        Drawn& d = same != drawnViews.end() ? *same : drawnViews.emplace_back();
        std::copy(r.rect, r.rect + 4, d.rect);
        d.at = now;
    }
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
    view.environmentMap = environment_;
    const float rect[4] = {r.rect[0] / r.screenWidth, r.rect[1] / r.screenHeight, r.rect[2] / r.screenWidth,
                           r.rect[3] / r.screenHeight};
    device.beginView(view, rect);
    // In the game's order: the mirrored room, the mirrored car, the room,
    // the car, its shadow.
    const core::Mat4 mirror = scaling(1.0f, -1.0f, 1.0f);
    const core::Mat4 turn = core::Mat4::rotationY(-spin_);
    if (mirror_) mirror_->draw(device, mirror, nullptr, true);
    if (car_ && mirror_) car_->drawReflection(device, mirror);
    if (room_) room_->draw(device, kind_ == Kind::Dyno ? core::Mat4::translation({0, -3, 0}) : core::Mat4::identity());
    for (size_t i = 0; i < rollers_.size(); ++i) {
        if (!rollers_[i]) continue;
        const core::Mat4 at = core::Mat4::translation(rollerAt_[i]);
        rollers_[i]->draw(device, i == 0 ? at * core::Mat4::rotationY(3.14f) : at);
    }
    if (plinth_) {
        const core::Mat4 about = core::Mat4::translation(plinthAt_) * turn *
                                 core::Mat4::translation({-plinthAt_.x, -plinthAt_.y, -plinthAt_.z});
        plinth_->draw(device, about);
    }
    if (car_) car_->draw(device);
    // The workshop's (and the dynamometer's) ground meshes are stretched to
    // the car, its neon drawn in the car's colour, added; the dealer's
    // shadow as it is (Open: whether the dealer's screens stretch it).
    const bool garage = kind_ == Kind::Garage || kind_ == Kind::Dyno;
    if (shadow_) shadow_->draw(device, garage ? turn * fitted(*shadow_) : turn);
    if (neon_ && neonOn_ && garage) neon_->draw(device, turn * fitted(*neon_), neonColour_, false, true);
    device.endView();
}

} // namespace play
