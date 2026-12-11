#pragma once

// The workshop's DYNAMOMETER (`car_rolling`; docs/formats/career.md,
// "Dynamometer"): the garage car on rollers, START DYNO TEST, the run's
// live readouts, then its results, the torque and power curves, and the
// last run's figures.

#include "front_end_engine.h"
#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/career/career.h"
#include "game/career/career_dyno.h"
#include "play/front_end_window.h"
#include "play/showroom_view.h"

#include <memory>
#include <string>
#include <vector>

namespace engstrom {

class CareerDynoScreen {
public:
    // Lets the 3D views go (a race is loading: the Vita's memory); each
    // opening makes them again.
    void releaseViews();
    CareerDynoScreen(gfx::Device& device, std::string gameDir, const std::vector<std::string>& strings,
                     bool widescreen);
    ~CareerDynoScreen();

    // Opened on garage car `car`; `mph`: the units; `sfx`: the AUDIO page's
    // SFX (the engine's volume).
    void open(play::FrontEndWindow& w, game::career::Career& career, int car, bool mph, float sfx);
    // True when it is left (OK at the end, or BACK).
    bool step(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds, float seconds);
    void animate(float seconds);

private:
    std::string line(int n) const;
    void say(play::FrontEndWindow& w, int line);
    void results(play::FrontEndWindow& w);
    void drawCurves(play::FrontEndWindow& w);

    gfx::Device& device_;
    std::string gameDir_;
    const std::vector<std::string>& strings_;
    bool widescreen_;
    game::career::Career* career_ = nullptr;
    int car_ = -1;
    bool mph_ = true;
    std::unique_ptr<game::career::Dynamometer> dyno_;
    std::unique_ptr<play::ShowroomView> view_;
    game::career::Dynamometer::State shown_ = game::career::Dynamometer::State::Ready;
    int curveFrames_ = 0;    // the curves draw in a sample a frame
    FrontEndEngine engine_;  // the car's engine
    float sfx_ = 1;
};

} // namespace engstrom
