#pragma once

// The CONTROLS page: the port's own key and pad mapping screen, drawn in the
// game's empty controls window (opts_ctl_pc; the game shows DirectInput's
// dialog there). One row per driving action (config/controls.toml), a
// keyboard and a pad column; SELECT on a cell waits for the key, button or
// stick wanted. DONE writes the driving bindings into the user's controls
// file (input::userControlsFile), which races read over the game's; BACK
// leaves it as it was. docs/port/frontend.md, "Control mapping".

#include "core/game_files.h"
#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "input/controls.h"
#include "platform/platform.h"
#include "play/front_end_window.h"

#include <array>
#include <set>
#include <string>
#include <vector>

namespace play {

class ControlsScreen {
public:
    // `files`: the game's (scripts.dat mounted: its controls files);
    // `userFile`: where the user's controls are kept (read if there);
    // `devices`: the platform's, read while waiting for a press; `strings`:
    // english.txt (DONE, RESET TO DEFAULTS).
    ControlsScreen(core::GameFiles& files, std::string userFile, const platform::Devices& devices,
                   const std::vector<std::string>& strings);

    void open(FrontEndWindow& w);
    enum class Result { None, Done, Back };
    // One step (1/60 s).
    Result step(FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds, float seconds);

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

    void load(bool defaults);
    Cell cell(const Row& row, Column column) const;
    std::string cellText(const Row& row, Column column) const;
    void show(FrontEndWindow& w);
    void startCapture();
    bool capture(input::Control& got, int& sign);  // a fresh press in the focused column, if any
    void assign(const input::Control& control, int sign);
    bool save() const;
    platform::GamepadFamily family() const;

    core::GameFiles& files_;
    std::string userFile_;
    const platform::Devices& devices_;
    std::vector<std::string> strings_;
    std::vector<Row> rows_;
    std::string keyboardText_ = "KEYBOARD", padText_ = "PAD", noneText_ = "-";
    std::string pressKeyText_ = "PRESS A KEY", pressPadText_ = "PRESS A BUTTON";
    std::vector<input::Binding> bindings_;  // DRIVER1's, game's and user's together
    std::vector<input::Binding> defaults_;  // the game's alone

    int focus_ = 0;  // a row, then RESET TO DEFAULTS, then DONE
    Column column_ = Column::Keyboard;
    bool capturing_ = false;
    float captureTime_ = 0;
    std::set<int> heldKeys_;  // held as the wait began: they count once let go
    std::set<std::pair<size_t, int>> heldButtons_;
    std::vector<std::array<float, size_t(platform::GamepadAxis::Count)>> restAxes_;
};

} // namespace play
