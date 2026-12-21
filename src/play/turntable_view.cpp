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
constexpr float kDriveIn = 900.0f;  // cm behind its place, as it starts in (Style::driveIn)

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
    if (shadowTexture_) device_.destroyTexture(shadowTexture_);
    if (shadowMesh_) device_.destroyMesh(shadowMesh_);
}

void TurntableView::show(const std::string& car, const assets::CarLook& look) {
    wanted_ = Wanted{car, look, std::nullopt};
    read();
}

void TurntableView::show(const std::string& car, const assets::CarLook& look, const Style& style) {
    wanted_ = Wanted{car, look, style};
    if (style.driveIn) visibility_ = 0.0f;  // the one before is gone at once: its picture is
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
    if (car_) place();
}

void TurntableView::place() {
    core::Mat4 at = core::Mat4::rotationY(yaw_);
    if (style_.driveIn) {
        const float left = 1.0f - visibility_;
        at = at * core::Mat4::translation({0.0f, 0.0f, -kDriveIn * left * left * left});
    }
    car_->setPlacement(at);
}

void TurntableView::makeShadow() {
    // Dark under the car, soft past its edges.
    constexpr int kSize = 64;
    std::vector<uint8_t> pixels(size_t(kSize * kSize) * 4, 0);
    for (int y = 0; y < kSize; ++y) {
        for (int x = 0; x < kSize; ++x) {
            const auto edge = [](int v) {
                const float from = 1.0f - std::fabs((float(v) + 0.5f) / float(kSize) * 2.0f - 1.0f);
                const float t = std::min(from / 0.45f, 1.0f);
                return t * t * (3.0f - 2.0f * t);
            };
            pixels[size_t(y * kSize + x) * 4 + 3] = uint8_t(235.0f * edge(x) * edge(y));
        }
    }
    shadowTexture_ = device_.createTexture(gfx::TextureFormat::RGBA8,
                                           {{uint32_t(kSize), uint32_t(kSize), pixels.data(), pixels.size()}});
    std::vector<gfx::Vertex> v(4);
    for (int i = 0; i < 4; ++i) {
        gfx::Vertex& p = v[size_t(i)];
        p = {};
        p.uv[0] = float(i & 1);
        p.uv[1] = float(i >> 1);
        p.position[0] = p.uv[0] - 0.5f;
        p.position[2] = p.uv[1] - 0.5f;
        p.normal[1] = 1.0f;
        std::fill(p.colour, p.colour + 4, uint8_t(255));
    }
    shadowMesh_ = device_.createMesh(v, {0, 1, 2, 1, 3, 2});
}

void TurntableView::install() {
    const Wanted w = std::move(*wanted_);
    wanted_.reset();
    std::shared_ptr<const core::ArchiveContents> contents = std::move(reading_->contents);
    reading_.reset();
    car_.reset();
    if (w.style) style_ = *w.style;
    if (style_.shadow && !shadowMesh_) makeShadow();
    try {
        car_ =
            std::make_unique<scene::CarModel>(device_, installDir_, w.car, nullptr, &w.look, true, std::move(contents));
    } catch (const std::exception& e) {
        core::logWarning(std::string("turntable: ") + e.what());
        return;
    }
    // Its lights off, the front wheels turned one way, the other or not.
    car_->setLights(style_.lights, false, style_.lights);
    const int r = int(random_() % 3);
    const float steer = style_.steer ? *style_.steer : r == 1 ? kSteer : r == 2 ? -kSteer : 0.0f;
    car_->setWheelPose(0, 0.0f, steer, 0.0f);
    car_->setWheelPose(1, 0.0f, steer, 0.0f);
    yaw_ = style_.startYaw;
    place();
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
    if (wanted_ && wanted_->style && wanted_->style->driveIn) return;  // (the one before)
    gfx::FrameParams view;
    view.view = core::Mat4::lookAt(style_.eye, style_.lookAt, {std::sin(style_.tilt), std::cos(style_.tilt), 0});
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
    const core::Mat4 turn = car_->placement();
    if (style_.shadow) {
        const core::Vec3 lo = car_->modelBoundsMin(), hi = car_->modelBoundsMax();
        gfx::DrawCall patch;
        patch.mesh = shadowMesh_;
        patch.indexCount = 6;
        patch.texture = shadowTexture_;
        patch.shading = gfx::Shading::Unlit;
        patch.blend = gfx::BlendMode::AlphaBlend;
        patch.fog = false;
        patch.doubleSided = true;
        patch.model = turn * core::Mat4::translation({(lo.x + hi.x) * 0.5f, 0.0f, (lo.z + hi.z) * 0.5f}) *
                      scaling((hi.x - lo.x) * 1.45f, 1.0f, (hi.z - lo.z) * 1.18f);
        device.draw(patch);
    }
    if (style_.mirror) car_->drawReflection(device, scaling(1.0f, -1.0f, 1.0f));
    car_->draw(device);
    if (disc_) disc_->draw(device, turn);
    if (hasNeon_) neon_->draw(device, turn * neonFit_, neonColour_, false, true);
    device.endView();
}

} // namespace play
