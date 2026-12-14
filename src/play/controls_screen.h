#pragma once

// The CONTROLS page: the port's own key and pad mapping screen, drawn in the
// game's empty controls window (opts_ctl_pc; the game shows DirectInput's
// dialog there). A preset row (CLASSIC, the game's; MODERN; CUSTOM, the
// player's: play::controlsPresets), then one row per driving action
// (config/controls.toml) with a keyboard and a pad column; SELECT on a cell
// waits for the key, button or stick wanted, and makes the preset CUSTOM.
// DONE keeps the preset (game::Options) and writes CUSTOM's bindings into
// the user's controls file, which races read over the game's; BACK leaves
// everything as it was. docs/port/frontend.md, "Control mapping".

#include "core/game_files.h"
#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/options/options.h"
#include "input/actions.h"
#include "input/controls.h"
#include "platform/platform.h"
#include "play/controls_preset.h"
#include "play/front_end_window.h"
#include "play/player_controls.h"

#include <array>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace play {

class ControlsScreen {
public:
    // `files`: the game's (scripts.dat mounted: its controls files);
    // `controls`: where the player's controls are kept (DONE keeps the
    // preset and CUSTOM's bindings there; the front end then saves the
    // options); `devices`: the platform's, read while waiting for a press;
    // `strings`: english.txt (DONE, RESET TO DEFAULTS).
    ControlsScreen(core::GameFiles& files, PlayerControls& controls, const platform::Devices& devices,
                   const std::vector<std::string>& strings);

    void open(FrontEndWindow& w);
    // Presses waited for only on these devices (split screen's player 2:
    // their pad); none: any.
    void setSeat(std::optional<input::Seat> seat) { seat_ = seat; }
    // The keyboard is this page's player's (no seat: everything is).
    bool keyboardMine() const { return !seat_ || seat_->keyboard; }
    // The rows and the page's words read again (a new language).
    void readText(const std::vector<std::string>& strings);
    enum class Result { None, Done, Back };
    // One step (1/60 s).
    Result step(FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds, float seconds);
    // A pointer on `button` (a cell, the preset, HOLD BRAKE..., RESET, DONE;
    // "" none): it is focused, and with `activate` (a tap, a click) used as
    // at once as SELECT would (a cell waits for its key; the preset steps
    // on) on the next step. A tap while a cell waits gives up the wait.
    // True when something was focused or given up.
    bool point(FrontEndWindow& w, const std::string& button, bool activate, frontend::UiSounds& sounds);

private:
    struct Row {
        std::string action;
        int half = 0;  // -1 the negative side (Control), +1 the positive (Control2), 0 the whole action
        std::string label;
    };
    enum class Column { Keyboard, Pad };
    // A cell's binding: an index into bindings_ and which of its controls
    // (or none).
    struct Cell {
        int binding = -1;
        bool second = false;
    };

    void load(const std::string& preset, std::vector<input::Binding>& out) const;
    int presetIndex() const;
    Cell cell(const Row& row, Column column) const;
    std::string cellText(const Row& row, Column column) const;
    void show(FrontEndWindow& w);
    void startCapture();
    bool capture(input::Control& got, int& sign);  // a fresh press in the focused column, if any
    void assign(const input::Control& control, int sign);
    // Takes `control` off the page's bindings but bindings_[kept] (the one
    // it was just given to).
    void release(const input::Control& control, int sign, size_t kept);
    bool save() const;
    platform::GamepadFamily family() const;

    core::GameFiles& files_;
    PlayerControls& controls_;
    const platform::Devices& devices_;
    std::vector<std::string> strings_;
    std::optional<input::Seat> seat_;
    std::vector<ControlsPreset> presets_;
    std::string preset_;  // on show
    std::string presetText_ = "PRESET";
    std::string reverseText_ = "HOLD BRAKE TO REVERSE";
    bool brakeReverses_ = false;  // its row, on show
    std::vector<Row> rows_;
    std::string keyboardText_ = "KEYBOARD", padText_ = "PAD", noneText_ = "-";
    std::string pressKeyText_ = "PRESS A KEY", pressPadText_ = "PRESS A BUTTON";
    std::vector<input::Binding> bindings_;  // DRIVER1's, game's and user's together
    std::vector<input::Binding> defaults_;  // the game's alone

    frontend::UiCode pointed_ = frontend::UiCode::None;  // a tap's, for the next step
    int focus_ = -2;  // -2 the preset, -1 HOLD BRAKE TO REVERSE, then the rows, RESET TO DEFAULTS, DONE
    Column column_ = Column::Keyboard;
    bool capturing_ = false;
    float captureTime_ = 0;
    std::set<int> heldKeys_;  // held as the wait began: they count once let go
    std::set<std::pair<size_t, int>> heldButtons_;
    std::vector<std::array<float, size_t(platform::GamepadAxis::Count)>> restAxes_;
};

} // namespace play
