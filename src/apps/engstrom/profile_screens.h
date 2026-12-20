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

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace engstrom {

class ProfileScreens {
public:
    // `strings`: the game's text; `gameDir`: the install (the bad-word lists).
    ProfileScreens(const std::vector<std::string>& strings, std::string gameDir);

    enum class Choice { None, Back, Done, Illegal };
    enum class Entry { Driver, Crew, Text };  // what the keyboard asks for

    // A new driver: everything entered so far forgotten.
    void start();
    // The keyboard set for `entry`: its title, and the text it starts from
    // (the game's default, "Player" / "MyCrew", or the name entered before),
    // shown until the first key replaces it.
    void ask(Entry entry, bool keepName = false);
    Entry asking() const { return entry_; }
    // Another window's text (the online forms'): its title, the text it
    // starts from (kept, typed onto), its most characters, which characters
    // it takes, and whether it shows as stars.
    struct TextEntry {
        std::string title, text;
        size_t most = 30;
        // Whether `c` may be typed `first` (into an empty text, or over the
        // starting text).
        std::function<bool(char c, bool first)> allowed;
        bool masked = false;
        bool symbols = true;      // SELECT3 shows the symbols page (the online keyboards)
        bool checkWords = false;  // DONE checks the bad words (the nickname)
    };
    void askText(TextEntry entry);
    // The text DONE took (Entry::Text).
    const std::string& text() const { return text_; }

    // The keyboard: its buttons by direction and SELECT; typed keys
    // (type); DONE checks the text (Done: taken; Illegal: a bad word; too
    // short: the NO sound and nothing).
    void openKeyboard(play::FrontEndWindow& w);
    Choice stepKeyboard(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    // A key typed on the keyboard: a character, or '\b' (backspace).
    void type(play::FrontEndWindow& w, char c, frontend::UiSounds& sounds);
    // DONE focused (the system keyboard's Enter: then SELECT presses it).
    void focusDone() {
        if (focus_) focus_->focus("DONE");
    }
    // The text shows as stars (a password).
    bool masked() const { return entry_ == Entry::Text && textEntry_.masked; }
    // The element the text shows in (a long entry's is the small one).
    std::string textElement() const {
        return entry_ == Entry::Text && textEntry_.most > 26 ? "STRING_SMALL" : "STRING";
    }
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
    bool symbolsShown_ = false;  // the symbols page (online)
    std::unique_ptr<frontend::ButtonFocus> focus_;
    std::string name_, crew_;
    TextEntry textEntry_;
    int logo_ = 0, phone_ = 0;
    bool wordsRead_ = false;
    std::vector<std::string> badWords_, goodWords_;
};

} // namespace engstrom
