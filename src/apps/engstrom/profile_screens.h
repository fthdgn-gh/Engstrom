#pragma once

// CREATE NEW DRIVER's screens (docs/formats/front-end.md, "The profile
// manager"): the on-screen keyboard (`keyboard`) for the driver's name and
// then the crew's, the crew logo (`cmschooselogo`) and the phone
// (`cmsmobilechoose`). The front end moves between them and saves the
// profile (`saveprofile`); this holds what is entered.

#include "frontend/button_focus.h"
#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "play/front_end_window.h"

#include <memory>
#include <string>
#include <vector>

namespace engstrom {

class ProfileScreens {
public:
    // `strings`: the game's text; `gameDir`: the install (the bad-word lists).
    ProfileScreens(const std::vector<std::string>& strings, std::string gameDir);

    enum class Choice { None, Back, Done, Illegal };
    enum class Entry { Driver, Crew };  // what the keyboard asks for

    // A new driver: everything entered so far forgotten.
    void start();
    // The keyboard set for `entry`: its title, and the text it starts from
    // (the game's default, "Player" / "MyCrew", or the name entered before),
    // shown until the first key replaces it.
    void ask(Entry entry, bool keepName = false);
    Entry asking() const { return entry_; }

    // The keyboard: its buttons by direction and SELECT; typed keys
    // (type); DONE checks the text (Done: taken; Illegal: a bad word; too
    // short: the NO sound and nothing).
    void openKeyboard(play::FrontEndWindow& w);
    Choice stepKeyboard(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    // A key typed on the keyboard: a character, or '\b' (backspace).
    void type(play::FrontEndWindow& w, char c, frontend::UiSounds& sounds);
    // The PC's Shift held or not, each frame: it flips the keys' case while
    // held, and pressing it cancels the on-screen SHIFT.
    void setShiftHeld(play::FrontEndWindow& w, bool held, frontend::UiSounds& sounds);

    // The crew logo: 19 of the window's 20 (the code leaves out _19).
    void openLogo(play::FrontEndWindow& w);
    Choice stepLogo(play::FrontEndWindow& w, frontend::UiCode code);
    // The phone: MOBILENAMES' row, its picture following.
    void openPhone(play::FrontEndWindow& w);
    Choice stepPhone(play::FrontEndWindow& w, frontend::UiCode code);

    const std::string& name() const { return name_; }
    const std::string& crew() const { return crew_; }
    int logo() const { return logo_; }
    int phone() const { return phone_; }

    // The game's name check: letters and digits only, lower case, holding a
    // word of profanities.txt and none of nonprofanities.txt.
    bool badName(const std::string& text);

private:
    std::string line(size_t n) const;
    void show(play::FrontEndWindow& w) const;
    bool allowed(char c) const;
    // The letter keys' case: upper when CAPS differs from SHIFT (on screen,
    // or the PC's held).
    bool upperShown() const { return caps_ != (shiftPending_ || shiftHeld_); }
    void add(char c, frontend::UiSounds& sounds);
    void erase();

    const std::vector<std::string>& strings_;
    std::string gameDir_;
    Entry entry_ = Entry::Driver;
    std::string text_;
    bool defaultShown_ = true;   // the first key replaces the text
    bool caps_ = false;          // CAPS (SELECT2): a lock
    bool shiftPending_ = false;  // the on-screen SHIFT: for the next key only
    bool shiftHeld_ = false;     // the PC's Shift
    std::unique_ptr<frontend::ButtonFocus> focus_;
    std::string name_, crew_;
    int logo_ = 0, phone_ = 0;
    bool wordsRead_ = false;
    std::vector<std::string> badWords_, goodWords_;
};

} // namespace engstrom
