#pragma once

// The OPTIONS menu and its pages in the front end (docs/formats/
// front-end.md, "Options"): the menu's rows as the game's code makes them,
// and each page's rows (buttons), sliders (meters), toggles and its own
// DONE / BACK rules, on game::Options. The front end runs the windows; this
// fills and steps them.

#include "frontend/button_focus.h"
#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/options/options.h"
#include "play/front_end_window.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace engstrom {

class OptionsScreens {
public:
    // `strings`: english.txt; `changed`: the options changed (the front end
    // applies the volumes).
    OptionsScreens(game::Options& options, const std::vector<std::string>& strings, std::function<void()> changed);

    // OPTIONS (opts_menu): CONTROLLER reads CONTROLS; STEERING WHEEL and
    // VOICE come in before DONE.
    void openMenu(play::FrontEndWindow& w);

    // A page (by its kind in the flow file: OptionsAudio, OptionsGame,
    // OptionsGraphics, OptionsWheel, OptionsVoice) as it opens.
    void openPage(const std::string& kind, play::FrontEndWindow& w);
    // One step of a page (1/60 s): `code` this step's input, `held` the
    // directions held now (the sliders move while one is). Done or Back:
    // the page is left (back to OPTIONS).
    enum class Result { None, Done, Back };
    Result stepPage(const std::string& kind, play::FrontEndWindow& w, frontend::UiCode code,
                    const frontend::UiKeys& held, float seconds, frontend::UiSounds& sounds);

private:
    std::string line(size_t n) const;
    std::string yesNo(bool yes) const;
    void showFocus(play::FrontEndWindow& w);  // the focused button highlighted
    // The slider of the focused row moves while LEFT or RIGHT is held.
    void slide(float& value, const frontend::UiKeys& held, float seconds) const;

    Result stepAudio(play::FrontEndWindow& w, frontend::UiCode code, const frontend::UiKeys& held, float seconds,
                     frontend::UiSounds& sounds);
    Result stepGame(play::FrontEndWindow& w, frontend::UiCode code, const frontend::UiKeys& held, float seconds,
                    frontend::UiSounds& sounds);
    Result stepGraphics(play::FrontEndWindow& w, frontend::UiCode code, const frontend::UiKeys& held, float seconds,
                        frontend::UiSounds& sounds);
    Result stepWheel(play::FrontEndWindow& w, frontend::UiCode code, const frontend::UiKeys& held, float seconds,
                     frontend::UiSounds& sounds);
    Result stepVoice(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    void showGame(play::FrontEndWindow& w);
    void showGraphics(play::FrontEndWindow& w);
    void showWheel(play::FrontEndWindow& w);

    game::Options& options_;
    const std::vector<std::string>& strings_;
    std::function<void()> changed_;
    std::unique_ptr<frontend::ButtonFocus> focus_;  // the open page's
    game::Options snapshot_;                        // as the page opened (BACK)
    game::Options working_;                         // the wheel page's copy (DONE commits it)
    float steering_ = 0.5f, detail_ = 0.75f;        // sliders kept until DONE
    float lastSfx_ = 0;                             // the SFX preview's last click
};

} // namespace engstrom
