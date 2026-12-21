#pragma once

// The Challenge Series' pictures (docs/port/challenge-series.md): the
// series' background, its last challenge's car drawn live over it in the
// series' own pose, and its name's lettering over both. Shown in the
// arcade windows' picture (IMAGEBOX1).

#include "assets/car/car_look.h"
#include "assets/frontend/challenge_series.h"
#include "gfx/device.h"
#include "play/front_end_window.h"
#include "play/turntable_view.h"

#include <memory>
#include <string>

namespace engstrom {

class SeriesPicture {
public:
    SeriesPicture(gfx::Device& device, const std::string& installDir, bool widescreen);

    // Shows `picture` in `w`, with this car in it (`carKey`: what tells one
    // dressed car from another).
    void show(play::FrontEndWindow& w, const assets::ChallengePicture& picture, int carKey, const std::string& car,
              const assets::CarLook& look);
    void step(float seconds);
    void setWidescreen(bool on);
    void release();  // a race starts: the car is let go

private:
    gfx::Device& device_;
    std::string installDir_;
    bool widescreen_;
    std::unique_ptr<play::TurntableView> view_;
    std::string shown_;  // the picture and car in view_
    bool hasCar_ = false;
};

} // namespace engstrom
