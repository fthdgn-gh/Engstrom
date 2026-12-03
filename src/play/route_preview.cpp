#include "play/route_preview.h"

#include "assets/track/atmosphere.h"
#include "core/log.h"
#include "core/text.h"
#include "scene/ui/view_lens.h"
#include "scene/view_atmosphere.h"

#include <algorithm>
#include <cmath>

namespace play {

namespace {

// docs/formats/game-modes.md, "The race list's car and map".
constexpr float kPi = 3.14159265f;
constexpr float kDistance = 240000.0f;  // the camera from the route's centre, cm
constexpr float kPitch = -0.4f;         // the orbit's pitch (the game's angle) once a race is selected
constexpr float kPitchMin = -1.5f, kPitchMax = -0.15f;
constexpr float kTurnRate = 0.3f;  // radians a second, with no input
constexpr float kEase = 0.1f;      // the view to the orbit's camera, per game frame
constexpr float kDropFrom = 20000.0f, kDropTo = 250.0f, kDropRate = 15000.0f;  // cm, cm a second
constexpr float kZoom = 0.6f;  // the view's zoom (its lens: scene::viewLens)
constexpr float kNear = 3999.0f, kFar = 5000000.0f;

float wrap(float a) {
    return std::remainder(a, 2.0f * kPi);
}

} // namespace

RoutePreview::RoutePreview(gfx::Device& device, const std::string& installDir, bool widescreen)
    : device_(device), widescreen_(widescreen), files_(installDir), turnRate_(kTurnRate), zoom_(kZoom) {
    for (const char* archive : {"ui.dat", "textures.dat", "mesh.dat", "models.dat"}) files_.mount(archive);
    try {
        city_ = std::make_unique<scene::PropModel>(device_, files_, "angel_city");
        // Its root's own mesh is a placeholder quad; the city is its children.
        city_->setHidden("angelcity_root", true);
    } catch (const std::exception& e) {
        core::logWarning(std::string("route map: ") + e.what());
    }
    if (auto atm = files_.read("atmospheres\\map.atm")) {
        light_ = scene::viewAtmosphere(assets::AtmosphereFile(std::string(atm->begin(), atm->end())));
    } else {
        core::logWarning("route map: no atmospheres\\map.atm");
    }
}

RoutePreview::~RoutePreview() = default;

void RoutePreview::load(const std::vector<std::string>& locations) {
    for (const std::string& location : locations) {
        const std::string key = core::toLower(location);
        if (routes_.count(key)) continue;
        Route route;
        try {
            route.model = std::make_unique<scene::PropModel>(device_, files_, "ui_" + key + "_gui");
        } catch (const std::exception& e) {
            core::logWarning(std::string("route map: ") + e.what());
            continue;
        }
        // The pivot: the route's "centre" node, itself not drawn.
        if (auto centre = route.model->nodeTransform("centre0")) {
            route.centre = {centre->m[3], centre->m[7], centre->m[11]};
        } else {
            const core::Vec3 lo = route.model->boundsMin(), hi = route.model->boundsMax();
            route.centre = {(lo.x + hi.x) * 0.5f, 0.0f, (lo.z + hi.z) * 0.5f};
        }
        route.model->setHidden("centre0", true);
        routes_[key] = std::move(route);
    }
}

void RoutePreview::select(const std::string& location) {
    selected_ = core::toLower(location);
    drop_ = kDropFrom;
    pitch_ = kPitch;
    turnRate_ = kTurnRate;
    zoom_ = kZoom;
    const auto it = routes_.find(selected_);
    if (it != routes_.end()) pivot_ = it->second.centre;
}

void RoutePreview::orbitPoint(core::Vec3 pivot, float turnRate, float zoom) {
    selected_.clear();
    pivot_ = pivot;
    pitch_ = kPitch;
    turnRate_ = turnRate;
    zoom_ = zoom;
    snap_ = true;
}

core::Vec3 RoutePreview::orbitCamera() const {
    // The camera kDistance behind the pivot, turned by the orbit's yaw and
    // pitch. The game's angles turn the other way from core::Mat4's, so
    // they are negated: its pitch of -0.4 puts the camera above the city.
    const core::Mat4 turn = core::Mat4::rotationY(-yaw_) * core::Mat4::rotationX(-pitch_);
    return pivot_ + turn.transformPoint({0.0f, 0.0f, -kDistance});
}

void RoutePreview::step(float seconds) {
    // The route drops onto the city.
    drop_ = std::clamp(drop_ - kDropRate * seconds, kDropTo, kDropFrom);
    // With no input the orbit turns by itself.
    yaw_ = wrap(yaw_ + turnRate_ * seconds);
    pitch_ = std::clamp(pitch_, kPitchMin, kPitchMax);
    // The view eases to the orbit's camera and to looking at the pivot from
    // there, a tenth of the way each game frame (1/60 s; at once the first
    // time).
    const core::Vec3 target = orbitCamera();
    const core::Vec3 look = pivot_ - target;
    const float targetYaw = std::atan2(look.x, look.z);
    const float targetPitch = std::atan2(look.y, std::sqrt(look.x * look.x + look.z * look.z));
    const float k = snap_ ? 1.0f : 1.0f - std::pow(1.0f - kEase, seconds * 60.0f);
    snap_ = false;
    eye_ = eye_ + (target - eye_) * k;
    viewYaw_ = wrap(viewYaw_ + wrap(targetYaw - viewYaw_) * k);
    viewPitch_ = viewPitch_ + (targetPitch - viewPitch_) * k;
}

void RoutePreview::draw(gfx::Device& device, const scene::UiScreen::ViewRect& r) const {
    if (!city_ || r.screenWidth <= 0.0f || r.screenHeight <= 0.0f) return;
    gfx::FrameParams view;
    const core::Vec3 forward{std::cos(viewPitch_) * std::sin(viewYaw_), std::sin(viewPitch_),
                             std::cos(viewPitch_) * std::cos(viewYaw_)};
    // Looked at a point far along the direction: the eye is hundreds of
    // thousands of cm out, where a float cannot hold eye + a unit step
    // (the view would shake).
    view.view = core::Mat4::lookAt(eye_, eye_ + forward * kDistance, {0, 1, 0});
    view.cameraPosition = eye_;
    const scene::ViewLens lens = scene::viewLens(zoom_, widescreen_);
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
    const auto it = routes_.find(selected_);
    if (it != routes_.end()) it->second.model->draw(device, core::Mat4::translation({0.0f, drop_, 0.0f}));
    device.endView();
}

} // namespace play
