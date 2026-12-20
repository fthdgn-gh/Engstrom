#pragma once

// The replay screen after a race (the results' REPLAY): hud_replay over the
// race played back from its start (docs/formats/race-hud.md, "The replay").
// Letterbox bars, the playback
// state, a progress bar, and an icon menu: HIDE, CHANGE VIEW, RESTART,
// SLOW-MO, PLAY, PAUSE, FAST FORWARD, EXIT; SELECT2 follows the next car,
// BACK exits. The UI action map drives it.

#include "frontend/window_transitions.h"
#include "input/actions.h"
#include "play/screen_settings.h"
#include "scene/ui/ui_screen.h"

#include <memory>
#include <string>
#include <vector>

namespace play {

class ReplayScreen {
public:
    ReplayScreen(gfx::Device& device, const ScreenSettings& o, std::vector<std::string> strings, int carCount);

    // What the player asked for this frame.
    enum class Command { None, Restart, ChangeView, NextCar, Exit };
    Command update(const input::Actions& ui);

    // The race seconds to simulate for `seconds` of real time: x1 playing,
    // x0.25 in slow motion, 0 paused; fast forward runs 0.25 s of race a
    // frame (one of the game's keyframes).
    float raceSeconds(float seconds) const;
    bool fastForward() const { return fastForward_; }
    // Sounds on only at normal speed.
    bool soundOn() const { return !paused_ && !fastForward_ && speed_ == 1.0f; }
    // Back to playing at normal speed (a restart).
    void play();
    // The attract demo's (docs/formats/replays.md, "The attract demo"): no
    // panel, "DEMO MODE - PRESS ANY BUTTON TO EXIT" and the logo; any press
    // exits; `touch`: "TAP THE SCREEN" instead (strings.toml's touch.demo).
    void setDemo(bool touch);
    // The window (re)opened, after the PLEASE WAIT: its elements' transitions
    // play again.
    void opened();
    // The keys down now count only once let go (after a box over it).
    void holdKeys(const input::Actions& ui);

    // `progress`: the playback time over the recording's length, 0..1;
    // `frameSeconds`: the frame's time, for the transitions.
    void draw(gfx::Device& device, float width, float height, float opened, float frameSeconds, float progress);

private:
    bool demo_ = false;
    void showPanel(bool on);

    std::unique_ptr<scene::UiScreen> window_;
    std::unique_ptr<frontend::WindowTransitions> transitions_;
    std::vector<std::string> strings_;
    int carCount_ = 1;
    float speed_ = 1.0f;
    bool paused_ = false, fastForward_ = false, hidden_ = false;
    bool leftHeld_ = true, rightHeld_ = true, selectHeld_ = true, nextHeld_ = true, backHeld_ = true;
};

} // namespace play
