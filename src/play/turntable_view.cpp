#include "play/turntable_view.h"

#include "assets/track/atmosphere.h"
#include "core/log.h"
#include "scene/environment.h"
#include "scene/ui/view_lens.h"
#include "scene/view_atmosphere.h"

#include <algorithm>
#include <cmath>

namespace play {

namespace {

// docs/formats/game-modes.md, "The race list's car and map".
constexpr float kFadeRate = 2.0f;  // visibility a second, out and in
// The game's angles turn the other way from core::Mat4::rotationY's, so
// its 2.64 rad as a car comes in and its 0.4 rad a second are negated here:
// the car comes in with its nose towards the camera's left and swings it
// round towards the camera, as the game's video shows.
constexpr float kSteer = 0.35f;      // the front wheels: straight, or this either way
constexpr float kNeonWidth = 1.25f;  // the neon over the car's footprint
constexpr float kNeonLength = 1.1f;
const core::Vec3 kLookAt{0, 20, 0};

core::Mat4 scaling(float x, float y, float z) {
    core::Mat4 m = core::Mat4::identity();
    m.m[0] = x;
    m.m[5] = y;
    m.m[10] = z;
    return m;
}

} // namespace

TurntableView::TurntableView(gfx::Device& device, const std::string& installDir, bool widescreen)
    : TurntableView(device, installDir, widescreen, Style{}) {}

TurntableView::TurntableView(gfx::Device& device, const std::string& installDir, bool widescreen, const Style& style)
    : device_(device),
      widescreen_(widescreen),
      style_(style),
      installDir_(installDir),
      files_(installDir),
      random_(std::random_device{}()) {
    for (const char* archive : {"ui.dat", "textures.dat", "cartextures.dat", "mesh.dat", "models.dat"}) {
        files_.mount(archive);
    }
    try {
        if (style_.disc) disc_ = std::make_unique<scene::PropModel>(device_, files_, "arcade_shadow");
        if (style_.neon) neon_ = std::make_unique<scene::PropModel>(device_, files_, "gen_neon");
    } catch (const std::exception& e) {
        core::logWarning(std::string("turntable: ") + e.what());
    }
    if (auto atm = files_.read("atmospheres\\arcadecars.atm")) {
        const assets::AtmosphereFile file(std::string(atm->begin(), atm->end()));
        light_ = scene::viewAtmosphere(file);
        environment_ = scene::sceneEnvironment(device_, installDir_, file);
    } else {
        core::logWarning("turntable: no atmospheres\\arcadecars.atm");
    }
}

TurntableView::~TurntableView() {
    if (environment_) device_.destroyTexture(environment_);
}

void TurntableView::show(const std::string& car, const assets::CarLook& look) {
    wanted_ = Wanted{car, look};
    read();
}

void TurntableView::read() {
    if (!wanted_ || (reading_ && (reading_->car == wanted_->car || !reading_->ticket.done()))) return;
    reading_ = std::make_unique<Reading>();
    reading_->car = wanted_->car;
    Reading* r = reading_.get();
    const std::string dir = installDir_;
    r->ticket = core::jobs().start([r, dir] { r->contents = scene::CarModel::readAhead(dir, r->car, true); });
}

void TurntableView::restart() {
    visibility_ = 0.6f;
    car_.reset();
}

void TurntableView::step(float seconds) {
    // A car waiting: out to black, then in with it; otherwise in.
    if (wanted_) {
        visibility_ = std::max(0.0f, visibility_ - kFadeRate * seconds);
        read();  // (the one before it done)
        if (visibility_ <= 0.0f && reading_->car == wanted_->car && reading_->ticket.done()) install();
    } else {
        visibility_ = std::min(1.0f, visibility_ + kFadeRate * seconds);
    }
    yaw_ = std::remainder(yaw_ + style_.spin * seconds, 2.0f * 3.14159265f);
    if (car_) car_->setPlacement(core::Mat4::rotationY(yaw_));
}

void TurntableView::install() {
    const Wanted w = std::move(*wanted_);
    wanted_.reset();
    std::shared_ptr<const core::ArchiveContents> contents = std::move(reading_->contents);
    reading_.reset();
    car_.reset();
    try {
        car_ =
            std::make_unique<scene::CarModel>(device_, installDir_, w.car, nullptr, &w.look, true, std::move(contents));
    } catch (const std::exception& e) {
        core::logWarning(std::string("turntable: ") + e.what());
        return;
    }
    // Its lights off, the front wheels turned one way, the other or not.
    car_->setLights(false, false, false);
    const int r = int(random_() % 3);
    const float steer = r == 1 ? kSteer : r == 2 ? -kSteer : 0.0f;
    car_->setWheelPose(0, 0.0f, steer, 0.0f);
    car_->setWheelPose(1, 0.0f, steer, 0.0f);
    yaw_ = style_.startYaw;
    car_->setPlacement(core::Mat4::rotationY(yaw_));
    // The neon, when fitted, over the car's footprint widened and lengthened.
    hasNeon_ = w.look.neon && neon_;
    if (hasNeon_) {
        std::copy(w.look.neonColour, w.look.neonColour + 3, neonColour_);
        const core::Vec3 lo = car_->modelBoundsMin(), hi = car_->modelBoundsMax();
        const core::Vec3 nlo = neon_->boundsMin(), nhi = neon_->boundsMax();
        const float sx = nhi.x > nlo.x ? (hi.x - lo.x) * kNeonWidth / (nhi.x - nlo.x) : 1.0f;
        const float sz = nhi.z > nlo.z ? (hi.z - lo.z) * kNeonLength / (nhi.z - nlo.z) : 1.0f;
        const core::Vec3 centre{(hi.x + lo.x) * 0.5f, 0.0f, (hi.z + lo.z) * 0.5f};
        const core::Vec3 neonCentre{(nhi.x + nlo.x) * 0.5f, nlo.y, (nhi.z + nlo.z) * 0.5f};
        neonFit_ = core::Mat4::translation(centre) * scaling(sx, 1.0f, sz) *
                   core::Mat4::translation({-neonCentre.x, -neonCentre.y, -neonCentre.z});
    }
}

void TurntableView::draw(gfx::Device& device, const scene::UiScreen::ViewRect& r) const {
    if (!car_ || r.screenWidth <= 0.0f || r.screenHeight <= 0.0f) return;
    gfx::FrameParams view;
    view.view = core::Mat4::lookAt(style_.eye, kLookAt, {0, 1, 0});
    view.cameraPosition = style_.eye;
    const scene::ViewLens lens = scene::viewLens(style_.zoom, widescreen_);
    view.fovX = lens.horizontal;
    view.fovY = lens.vertical;
    view.zNear = 10.0f;
    view.zFar = 100000.0f;
    view.hasAtmosphere = true;
    view.atmosphere = light_;
    view.environmentMap = environment_;
    const float rect[4] = {r.rect[0] / r.screenWidth, r.rect[1] / r.screenHeight, r.rect[2] / r.screenWidth,
                           r.rect[3] / r.screenHeight};
    device.beginView(view, rect);
    // In the game's order: the reflection, the car, the disc, the neon.
    const core::Mat4 turn = core::Mat4::rotationY(yaw_);
    if (style_.mirror) car_->drawReflection(device, scaling(1.0f, -1.0f, 1.0f));
    car_->draw(device);
    if (disc_) disc_->draw(device, turn);
    if (hasNeon_) neon_->draw(device, turn * neonFit_, neonColour_, false, true);
    device.endView();
}

} // namespace play
