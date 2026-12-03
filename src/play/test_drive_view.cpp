#include "play/test_drive_view.h"

#include "assets/track/atmosphere.h"
#include "core/log.h"
#include "scene/environment.h"
#include "scene/ui/view_lens.h"
#include "scene/view_atmosphere.h"

#include <cmath>

namespace play {

namespace {

constexpr float kStep = 1.0f / 60.0f;           // the wheels turn on the game's frames
const core::Vec3 kGarageAt{0.0f, 52.0f, 0.0f};  // where the scene puts its model

core::Mat4 scaling(float x, float y, float z) {
    core::Mat4 m = core::Mat4::identity();
    m.m[0] = x;
    m.m[5] = y;
    m.m[10] = z;
    return m;
}

} // namespace

TestDriveView::TestDriveView(gfx::Device& device, const std::string& installDir, bool widescreen,
                             const std::vector<Car>& cars, const std::string& atmosphere)
    : device_(device), widescreen_(widescreen), files_(installDir) {
    for (const char* archive : {"ui.dat", "textures.dat", "cartextures.dat", "mesh.dat", "models.dat"}) {
        files_.mount(archive);
    }
    try {
        garage_ = std::make_unique<scene::PropModel>(device_, files_, "outsidegarage");
        shadow_ = std::make_unique<scene::PropModel>(device_, files_, "gen_shadow");
    } catch (const std::exception& e) {
        core::logWarning(std::string("test drive scene: ") + e.what());
    }
    for (const Car& c : cars) {
        Shown shown;
        try {
            shown.model = std::make_unique<scene::CarModel>(device_, installDir, c.id, nullptr, &c.look, false);
            shown.model->setLights(false, false, false);
        } catch (const std::exception& e) {
            core::logWarning(std::string("test drive scene: ") + e.what());
        }
        cars_.push_back(std::move(shown));
    }
    if (auto atm = files_.read("atmospheres\\" + atmosphere + ".atm")) {
        const assets::AtmosphereFile file(std::string(atm->begin(), atm->end()));
        light_ = scene::viewAtmosphere(file);
        environment_ = scene::sceneEnvironment(device_, installDir, file);
    } else {
        core::logWarning("test drive scene: no atmospheres\\" + atmosphere + ".atm");
    }
}

TestDriveView::~TestDriveView() {
    if (environment_) device_.destroyTexture(environment_);
}

void TestDriveView::pose(int i, const physics::Vehicle& vehicle, float seconds) {
    if (i < 0 || size_t(i) >= cars_.size() || !cars_[size_t(i)].model) return;
    Shown& c = cars_[size_t(i)];
    const core::Mat4 at = vehicle.placement();
    c.model->setPlacement(at);
    // The wheels roll with their spin, each 1/60 s.
    c.pending += seconds;
    while (c.pending >= kStep) {
        c.pending -= kStep;
        for (int w = 0; w < vehicle.wheelCount() && w < 4; ++w) c.roll[size_t(w)] += vehicle.wheelInfo(w).spin * kStep;
    }
    for (int w = 0; w < vehicle.wheelCount() && w < 4; ++w) {
        const physics::Vehicle::WheelInfo& info = vehicle.wheelInfo(w);
        c.model->setWheelPose(w, info.lift, info.steer, c.roll[size_t(w)]);
    }
    // Its shadow on the ground under it, turned with it and stretched to it
    // (docs/formats/effects.md, "Car shadow and neon": 1.25 x its width, its
    // length).
    if (shadow_) {
        const core::Vec3 c0 = c.model->modelBoundsMin(), c1 = c.model->modelBoundsMax();
        const core::Vec3 m0 = shadow_->boundsMin(), m1 = shadow_->boundsMax();
        const float sx = m1.x > m0.x ? 1.25f * (c1.x - c0.x) / (m1.x - m0.x) : 1.0f;
        const float sz = m1.z > m0.z ? (c1.z - c0.z) / (m1.z - m0.z) : 1.0f;
        const core::Vec3 origin = at.transformPoint({0, 0, 0});
        const core::Vec3 ahead = at.transformPoint({0, 0, 1});
        const float yaw = std::atan2(ahead.x - origin.x, ahead.z - origin.z);
        c.shadow =
            core::Mat4::translation({origin.x, 0.0f, origin.z}) * core::Mat4::rotationY(yaw) * scaling(sx, 1.0f, sz);
    }
}

void TestDriveView::draw(gfx::Device& device, const scene::UiScreen::ViewRect& r) const {
    if (r.screenWidth <= 0.0f || r.screenHeight <= 0.0f) return;
    gfx::FrameParams view;
    view.view = core::Mat4::lookAt(eye_, look_, {0, 1, 0});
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
    if (garage_) garage_->draw(device, core::Mat4::translation(kGarageAt));
    for (const Shown& c : cars_) {
        if (c.model) c.model->draw(device);
    }
    for (const Shown& c : cars_) {
        if (c.model && shadow_) shadow_->draw(device, c.shadow);
    }
    device.endView();
}

} // namespace play
