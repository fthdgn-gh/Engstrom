#include "play/city_map_view.h"

#include "assets/track/atmosphere.h"
#include "core/log.h"
#include "scene/ui/view_lens.h"
#include "scene/view_atmosphere.h"

#include <algorithm>
#include <cmath>

namespace play {

namespace {

// docs/formats/career.md, "The city map".
constexpr float kStep = 1.0f / 60.0f;
const char* const kDistrictModels[9] = {"ui_westanderson", "ui_sanricardo", "ui_campbellhills",
                                        "ui_downtown",     "ui_angelnorth", "ui_westanderson",
                                        "ui_southside",    "ui_eastangel",  "ui_engstrom"};
// What the camera orbits for each view (the overview, then crews 1..8).
const core::Vec3 kTargets[9] = {{151209, 9000, -306204}, {280589, 9000, -253165}, {355401, 9000, -409405},
                                {161209, 9000, -146204}, {-152652, 9000, -2689},  {-104294, 9000, -166310},
                                {-85101, 9000, -314828}, {115305, 9000, -454087}, {144842, 9000, -298442}};
constexpr float kOverview = 400000.0f, kCrew = 300000.0f;  // the camera's distance, cm
constexpr float kPitchMin = -1.5f, kPitchMax = -0.4f;
constexpr float kOrbit = -0.1f;  // rad a second
constexpr float kEase = 0.1f;    // of the way a game frame
constexpr float kNear = 4000.0f, kFar = 5000000.0f;

float wrap(float a) {
    return std::remainder(a, 6.2831853f);
}

} // namespace

CityMapView::CityMapView(gfx::Device& device, const std::string& installDir, bool widescreen)
    : device_(device), widescreen_(widescreen), files_(installDir) {
    for (const char* archive : {"ui.dat", "textures.dat", "mesh.dat", "models.dat"}) files_.mount(archive);
    try {
        city_ = std::make_unique<scene::PropModel>(device_, files_, "angel_city");
        city_->setHidden("angelcity_root", true);
    } catch (const std::exception& e) {
        core::logWarning(std::string("city map: ") + e.what());
    }
    for (int k = 0; k < kDistricts; ++k) {
        try {
            districts_[size_t(k)] = std::make_unique<scene::PropModel>(device_, files_, kDistrictModels[k]);
        } catch (const std::exception& e) {
            core::logWarning(std::string("city map: ") + e.what());
        }
        tints_[size_t(k)] = {1, 1, 1, 0.2f};
    }
    if (auto atm = files_.read("atmospheres\\respect.atm")) {
        light_ = scene::viewAtmosphere(assets::AtmosphereFile(std::string(atm->begin(), atm->end())));
    } else {
        core::logWarning("city map: no atmospheres\\respect.atm");
    }
    pivot_ = target_ = kTargets[0];
    eye_ = orbitEye();
}

CityMapView::~CityMapView() = default;

void CityMapView::setTint(int district, uint32_t argb) {
    if (district < 0 || district >= kDistricts) return;
    tints_[size_t(district)] = {float((argb >> 16) & 0xff) / 255.0f, float((argb >> 8) & 0xff) / 255.0f,
                                float(argb & 0xff) / 255.0f, float(argb >> 24) / 255.0f};
}

void CityMapView::show(int view) {
    view_ = std::clamp(view, 0, kDistricts - 1);
    // The orbit starts again: further out for the overview.
    distance_ = view_ == 0 ? kOverview : kCrew;
    yaw_ = -1.57f;
    pitch_ = std::clamp(-0.12f, kPitchMin, kPitchMax);
    target_ = kTargets[view_];
}

core::Vec3 CityMapView::orbitEye() const {
    const core::Mat4 turn = core::Mat4::rotationY(-yaw_) * core::Mat4::rotationX(-pitch_);
    return pivot_ + turn.transformPoint({0, 0, -distance_});
}

void CityMapView::step(float seconds) {
    pending_ += seconds;
    while (pending_ >= kStep) {
        pending_ -= kStep;
        yaw_ = wrap(yaw_ + kOrbit * kStep);
        // The pivot glides to the view's target, the camera to the orbit.
        const float k = snap_ ? 1.0f : kEase;
        pivot_ = pivot_ + (target_ - pivot_) * k;
        eye_ = eye_ + (orbitEye() - eye_) * k;
        snap_ = false;
    }
}

void CityMapView::draw(gfx::Device& device, const scene::UiScreen::ViewRect& r) const {
    if (!city_ || r.screenWidth <= 0.0f || r.screenHeight <= 0.0f) return;
    gfx::FrameParams view;
    const core::Vec3 forward = pivot_ - eye_;
    view.view = core::Mat4::lookAt(eye_, eye_ + forward, {0, 1, 0});
    view.cameraPosition = eye_;
    const scene::ViewLens lens = scene::viewLens(1.0f, widescreen_);
    view.fovX = lens.horizontal;
    view.fovY = lens.vertical;
    view.zNear = kNear;
    view.zFar = kFar;
    view.hasAtmosphere = true;
    view.atmosphere = light_;
    const float rect[4] = {r.rect[0] / r.screenWidth, r.rect[1] / r.screenHeight, r.rect[2] / r.screenWidth,
                           r.rect[3] / r.screenHeight};
    device.beginView(view, rect);
    city_->draw(device, core::Mat4::identity());
    // The districts over the city (the sixth higher), all on the overview,
    // else the shown crew's.
    for (int k = 0; k < kDistricts; ++k) {
        if (!districts_[size_t(k)] || (view_ != 0 && k != view_)) continue;
        const float lift = k == 6 ? 4000.0f : 2000.0f;
        // Added to the city (the game sets its overlay material's Additive).
        districts_[size_t(k)]->draw(device, core::Mat4::translation({0.0f, lift, 0.0f}), tints_[size_t(k)].data(),
                                    false, true, true);
    }
    device.endView();
}

} // namespace play
