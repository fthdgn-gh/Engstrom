#include "apps/engstrom/series_picture.h"

namespace engstrom {

namespace {

constexpr float kDegrees = 3.14159265f / 180.0f;
constexpr const char* kPicture = "IMAGEBOX1";
constexpr const char* kCar = "SERIES_CAR";
constexpr const char* kName = "SERIES_NAME";

} // namespace

SeriesPicture::SeriesPicture(gfx::Device& device, const std::string& installDir, bool widescreen)
    : device_(device), installDir_(installDir), widescreen_(widescreen) {}

void SeriesPicture::show(play::FrontEndWindow& w, const assets::ChallengePicture& picture, int carKey,
                         const std::string& car, const assets::CarLook& look) {
    scene::UiScreen& screen = w.screen();
    const assets::UiElement* box = screen.window().find(kPicture);
    if (!box) return;
    if (!screen.has(kCar)) {
        assets::UiElement view = *box, name = *box;  // where the picture is
        view.type = "3d";
        view.id = kCar;
        view.properties.clear();
        name.id = kName;
        screen.insertElement(kPicture, name);
        screen.insertElement(kPicture, view);
    }
    screen.setView(kCar, [this](gfx::Device& d, const scene::UiScreen::ViewRect& r) {
        if (view_ && hasCar_) view_->draw(d, r);  // (release() may have let it go)
    });
    screen.setTexture(kPicture, picture.art);
    screen.setVisible(kName, !picture.title.empty());
    if (!picture.title.empty()) screen.setTexture(kName, picture.title);
    hasCar_ = picture.hasPose && !car.empty();
    if (!hasCar_) return;
    const std::string key = picture.art + "/" + std::to_string(carKey);
    if (view_ && key == shown_) return;
    shown_ = key;
    play::TurntableView::Style style;
    const assets::ChallengePicture::Pose& p = picture.pose;
    style.startYaw = p.yaw * kDegrees;
    style.spin = 0.0f;
    style.eye = {0.0f, p.height, -p.distance};
    style.lookAt = {p.side, p.up, 0.0f};
    style.tilt = p.tilt * kDegrees;
    style.steer = p.steer * kDegrees;
    style.zoom = p.zoom;
    style.lights = p.lights;
    style.driveIn = true;
    style.mirror = style.disc = false;
    style.shadow = true;
    if (!view_) view_ = std::make_unique<play::TurntableView>(device_, installDir_, widescreen_, style);
    view_->show(car, look, style);
}

void SeriesPicture::step(float seconds) {
    if (view_ && hasCar_) view_->step(seconds);
}

void SeriesPicture::setWidescreen(bool on) {
    widescreen_ = on;
    if (view_) view_->setWidescreen(on);
}

void SeriesPicture::release() {
    view_.reset();
    shown_.clear();
}

} // namespace engstrom
