#pragma once

// The workshop's DYNAMOMETER (`car_rolling`; docs/formats/career.md,
// "Dynamometer"): the garage car on rollers, START DYNO TEST, the run's
// live readouts, then its results, the torque and power curves, and the
// last run's figures.

#include "audio/mixer.h"
#include "audio/output.h"
#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/audio/engine_voices.h"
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
    // The car's engine heard (its bank, its voices on a mixer of the
    // screen's own), and silenced.
    void startEngine(const std::string& bank);
    void stopEngine();
    void soundEngine(float seconds);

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
    int curveFrames_ = 0;  // the curves draw in a sample a frame
    std::unique_ptr<audio::Mixer> mixer_;
    std::unique_ptr<audio::Output> output_;
    std::unique_ptr<game::EngineBank> bank_;
    std::unique_ptr<game::EngineVoices> engine_;
    float sfx_ = 1;
};

} // namespace engstrom
