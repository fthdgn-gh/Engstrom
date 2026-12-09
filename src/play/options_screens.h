#pragma once

// The OPTIONS menu and its pages (docs/formats/front-end.md, "Options"), in
// the front end and in a race's pause: the menu's rows as the game's code
// makes them, and each page's rows (buttons), sliders (meters), toggles and
// its own DONE / BACK rules, on game::Options. The front end or the pause
// runs the windows; this fills and steps them.

#include "assets/frontend/languages.h"
#include "frontend/button_focus.h"
#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/options/options.h"
#include "play/front_end_window.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace play {

class OptionsScreens {
public:
    // `strings`: english.txt; `changed`: the options changed (the front end
    // applies the volumes).
    OptionsScreens(game::Options& options, const std::vector<std::string>& strings, std::function<void()> changed);

    // OPTIONS (opts_menu, opts_ingame_menu): CONTROLLER reads CONTROLS, and
    // is not there in a race; STEERING WHEEL and VOICE come in before DONE;
    // DISPLAY (Engstrom's, config/display.toml) after GRAPHICS, not in a race
    // and not on a device whose display cannot change.
    // `voice`: the VOICE row (none for split screen's player 2's pause);
    // `controls`: CONTROLS in a race too (Engstrom's, for player 2).
    void openMenu(FrontEndWindow& w, bool inRace = false, bool voice = true, bool controls = false);

    // The languages the GAME page offers (the front end's; the race's GAME
    // window has no LANGUAGE row). Its row sits where the game's VIBRATION
    // row is, which PC never shows; DONE keeps the choice in the options
    // (the front end then changes the language).
    void setLanguages(std::vector<assets::Language> languages) { languages_ = std::move(languages); }
    // The desktop's size, for the DISPLAY page (its full screen, and the
    // largest window it offers).
    void setDesktop(int width, int height) { desktopWidth_ = width, desktopHeight_ = height; }
    // Whether the device can change its display at all; when not, OPTIONS
    // has no DISPLAY row (default: it can).
    void setDisplayChangeable(bool changeable) { displayChangeable_ = changeable; }
    // A split-screen race's pages: the GAME page's MAP row shows NO and
    // does not change (docs/formats/split-screen.md, "Pause").
    void setSplitScreen(bool on) { split_ = on; }
    // The DISPLAY page's own words (config/strings.toml "display.<key>").
    std::string displayText(const std::string& key) const;
    // Whether the screen takes fingers: OPTIONS then has a TOUCH row (the
    // touch keys' look, steering, and whether they show; Engstrom's).
    void setTouch(bool on) { touch_ = on; }
    std::string touchText(const std::string& key) const;
    // The DISPLAY page's DONE changed the display (the front end applies it
    // and asks to keep it).
    bool takeDisplayChanged() {
        const bool c = displayChanged_;
        displayChanged_ = false;
        return c;
    }

    // A page (by its kind in the flow file: OptionsAudio, OptionsGame,
    // OptionsGraphics, OptionsWheel, OptionsVoice) as it opens. The race's
    // AUDIO and GAME windows have fewer rows; the rules are the same.
    void openPage(const std::string& kind, FrontEndWindow& w);
    // One step of a page (1/60 s): `code` this step's input, `held` the
    // directions held now (the sliders move while one is). Done or Back:
    // the page is left (back to OPTIONS).
    // Songs: AUDIO's SOUNDTRACKS row (the front end opens its page).
    enum class Result { None, Done, Back, Songs };
    Result stepPage(const std::string& kind, FrontEndWindow& w, frontend::UiCode code, const frontend::UiKeys& held,
                    float seconds, frontend::UiSounds& sounds);

private:
    std::string line(size_t n) const;
    std::string yesNo(bool yes) const;
    void showFocus(FrontEndWindow& w);  // the focused button highlighted
    // The slider of the focused row moves while LEFT or RIGHT is held.
    void slide(float& value, const frontend::UiKeys& held, float seconds) const;

    Result stepAudio(FrontEndWindow& w, frontend::UiCode code, const frontend::UiKeys& held, float seconds,
                     frontend::UiSounds& sounds);
    Result stepGame(FrontEndWindow& w, frontend::UiCode code, const frontend::UiKeys& held, float seconds,
                    frontend::UiSounds& sounds);
    Result stepGraphics(FrontEndWindow& w, frontend::UiCode code, const frontend::UiKeys& held, float seconds,
                        frontend::UiSounds& sounds);
    Result stepWheel(FrontEndWindow& w, frontend::UiCode code, const frontend::UiKeys& held, float seconds,
                     frontend::UiSounds& sounds);
    Result stepVoice(FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    void showGame(FrontEndWindow& w);
    size_t languageIndex() const;
    void showGraphics(FrontEndWindow& w);
    void showWheel(FrontEndWindow& w);
    // DISPLAY and TOUCH: the GRAPHICS page's layout, three of its rows (DISPLAY four).
    void threeRows(FrontEndWindow& w, bool fourth = false);  // fourth: LIGHT FLARES' row kept too
    void openDisplay(FrontEndWindow& w);
    void openTouch(FrontEndWindow& w);
    void showTouch(FrontEndWindow& w);
    Result stepTouch(FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    void showDisplay(FrontEndWindow& w);
    Result stepDisplay(FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);

    game::Options& options_;
    const std::vector<std::string>& strings_;
    std::function<void()> changed_;
    std::unique_ptr<frontend::ButtonFocus> focus_;  // the open page's
    game::Options snapshot_;                        // as the page opened (BACK)
    game::Options working_;                         // the wheel page's copy (DONE commits it)
    float steering_ = 0.5f, detail_ = 0.75f;        // sliders kept until DONE
    float lastSfx_ = 0;                             // the SFX preview's last click
    std::vector<assets::Language> languages_;       // the GAME page's LANGUAGE row (none: no row)
    std::string language_;                          // its choice until DONE
    int desktopWidth_ = 0, desktopHeight_ = 0;
    bool displayChangeable_ = true;
    bool split_ = false;
    std::vector<std::pair<int, int>> resolutions_;  // the DISPLAY page's
    size_t resolution_ = 0;                         // its choice until DONE
    bool fullscreen_ = false, widescreen_ = true;   // the same
    int antialiasing_ = 0;                          // the same
    bool displayChanged_ = false;
    bool touch_ = false;                      // a TOUCH row
    std::string touchStyle_, touchSteering_;  // the TOUCH page's choices until DONE
    bool touchKeys_ = true;
};

} // namespace play
