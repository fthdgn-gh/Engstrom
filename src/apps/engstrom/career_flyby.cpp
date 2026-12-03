#include "career_flyby.h"

#include <algorithm>

namespace engstrom {

namespace {

// docs/formats/career.md, "The opening".
constexpr float kTurnRate = 0.1f;  // the map's turn, radians a second
constexpr float kZoom = 1.0f;
constexpr float kFade = 1.0f;  // seconds, from black and back

} // namespace

void CareerFlyby::setWidescreen(bool on) {
    widescreen_ = on;
    if (map_) map_->setWidescreen(on);
}

void CareerFlyby::open(play::FrontEndWindow& w, core::Vec3 pivot) {
    if (!map_) map_ = std::make_unique<play::RoutePreview>(device_, gameDir_, widescreen_);
    map_->orbitPoint(pivot, kTurnRate, kZoom);
    fade_ = kFade;
    narrated_ = fadingOut_ = done_ = false;
    scene::UiScreen& s = w.screen();
    s.setAlpha("FADE", 1.0f);
    play::RoutePreview* map = map_.get();
    s.setView("MAP3D", [map](gfx::Device& dev, const scene::UiScreen::ViewRect& r) { map->draw(dev, r); });
}

CareerFlyby::Step CareerFlyby::step(play::FrontEndWindow& w, frontend::UiCode code, float seconds, bool narrating) {
    // The black box over the map: clearing for the first second, darkening
    // again for the last.
    if (fade_ > 0.0f) {
        fade_ = std::max(fade_ - seconds, 0.0f);
        w.screen().setAlpha("FADE", narrated_ ? 1.0f - fade_ / kFade : fade_ / kFade);
    }
    // The narration over: the fade to black.
    if (narrated_ && !fadingOut_ && !narrating) {
        fade_ = kFade;
        fadingOut_ = true;
    }
    Step result = Step::None;
    if (fade_ <= 0.0f) {
        if (!narrated_) {
            narrated_ = true;
            result = Step::Narrate;
        } else if (!narrating) {
            done_ = true;
        }
    }
    if (code == frontend::UiCode::Select) return Step::Skipped;
    return done_ ? Step::Done : result;
}

void CareerFlyby::animate(float seconds) {
    if (map_) map_->step(seconds);
}

} // namespace engstrom
