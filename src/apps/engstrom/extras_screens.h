#pragma once

// The main menu's EXTRAS (docs/formats/front-end.md, "Extras"): the
// high-score viewer (`viewhiscores`), the credits (`credits`) and the cheats
// (`CMSCheats`). The menu itself and its SHOWOFF TUTORIAL VIDEOS are the
// front end's (config/frontend.toml).

#include "frontend/button_focus.h"
#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "play/front_end_window.h"

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace engstrom {

class ExtrasScreens {
public:
    // `strings`: the game's text; `recordsPath`: where the lap records are
    // read from now (the port's copy, else the game's file; empty: none).
    ExtrasScreens(const std::vector<std::string>& strings, std::function<std::string()> recordsPath);

    enum class Choice { None, Back, Applied, Invalid };

    // HI-SCORES: a district chosen at the bottom, its twelve routes' records
    // in four columns.
    void openHiScores(play::FrontEndWindow& w);
    Choice stepHiScores(play::FrontEndWindow& w, frontend::UiCode code);

    // CREDITS: four pages scrolling up; MORE the next.
    void openCredits(play::FrontEndWindow& w);
    Choice stepCredits(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);

    // CHEATS: four letters, A-Z and . on UP / DOWN, LEFT / RIGHT between
    // them; SELECT checks them against config/cheats.toml. Applied: the
    // effect and message of the code entered (cheatEffect, cheatMessage).
    void openCheats(play::FrontEndWindow& w);
    Choice stepCheats(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    // A pointer at x, y on the cheats: a letter there focused; with
    // `activate` (a tap), one just above it (its UP arrow's place) or below
    // it stepped as UP or DOWN would, on the next step. `reach`: a finger's
    // size. True when it was on a letter or its arrows' place.
    bool pointCheats(play::FrontEndWindow& w, float x, float y, float reach, bool activate,
                     frontend::UiSounds& sounds);
    const std::string& cheatEffect() const { return cheatEffect_; }
    int cheatMessage() const { return cheatMessage_; }
    // A cheat's own text (cheats.toml `text`) in `language`, else English;
    // "" when it has none.
    std::string cheatText(const std::string& language) const;

private:
    std::string line(size_t n) const;
    void showLetters(play::FrontEndWindow& w);
    void showDistrict(play::FrontEndWindow& w);
    void showCredits(play::FrontEndWindow& w);

    const std::vector<std::string>& strings_;
    std::function<std::string()> recordsPath_;
    int district_ = -1;                             // the one shown
    int page_ = 0;                                  // the credits'
    std::unique_ptr<frontend::ButtonFocus> focus_;  // the cheats' letters
    char letters_[4] = {'A', 'A', 'A', 'A'};
    frontend::UiCode pointed_ = frontend::UiCode::None;  // a tap's step, for the next step
    std::string cheatEffect_;
    int cheatMessage_ = 0;
    std::map<std::string, std::string> cheatText_;  // by language id
};

} // namespace engstrom
