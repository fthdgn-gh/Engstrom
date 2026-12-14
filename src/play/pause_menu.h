#pragma once

// A race's pause and the way out of it (docs/formats/race-hud.md, "The
// pause"): hud_pause over the frozen race with CONTINUE, RESTART, OPTIONS
// and ABANDON RACE; the yes/no boxes of RESTART and ABANDON RACE; the black
// LOADING screen of a restart and the fade back from it; the PLEASE WAIT
// screen on the way out; OPTIONS (opts_ingame_bg, its menu and the pages,
// play::OptionsScreens). And the replay's "Quit Replay?". The UI action map
// drives it; the race (play::TrackSession) acts on its commands.

#include "frontend/navigator.h"
#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/options/options.h"
#include "input/actions.h"
#include "play/controls_screen.h"
#include "play/front_end_window.h"
#include "play/movie_player.h"
#include "play/msg_box.h"
#include "play/options_screens.h"
#include "play/screen_settings.h"
#include "play/ui_keys.h"
#include "scene/ui/ui_screen.h"

#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace play {

class PauseMenu {
public:
    // `strings`: english.txt; `sound` plays a UI sound by name; `notYet`:
    // the note for what the port does not have yet. OPTIONS changes
    // `options` (null: no pages, the note instead): `changed` as they
    // change, `save` as a page is left.
    struct OptionsHooks {
        game::Options* options = nullptr;
        bool touch = false;  // OPTIONS has TOUCH (the screen takes fingers)
        std::function<void()> changed, save;
        // Split screen: player 2's CONTROLS page (Engstrom's; their OPTIONS
        // list shows CONTROLS), and what follows their DONE on it.
        ControlsScreen* secondControls = nullptr;
        std::function<void()> secondControlsSaved;
    };
    PauseMenu(gfx::Device& device, const ScreenSettings& settings, std::vector<std::string> strings,
              std::function<void(const std::string&)> sound, std::string notYet, OptionsHooks options);

    // A career test drive's: no RESTART, and ABANDON RACE asks only "QUIT
    // RACE? / ARE YOU SURE?".
    void setTestDrive();
    // A LAN race's (docs/formats/front-end.md, "LAN"): no RESTART; a
    // client's ABANDON RACE reads "Leave Session" (2008) and asks "Leave game
    // session? / ARE YOU SURE?" (1537, 86).
    void setLan(bool host);
    // An online career pink slip's (docs/formats/front-end.md, "Pink
    // slips"): ABANDON RACE asks "Quitting will result in a race forfeit and
    // loss of your car." (1599) and "ARE YOU SURE?"; off once the opponent
    // has quit.
    void setPinkSlip(bool on) { pinkSlip_ = on; }
    // The last Leave was that question's YES: the session is left (the host
    // too), not only the race.
    bool forfeiting() const { return forfeiting_; }
    // The LAN results' End Race / Leave Session: the host "End Race / ARE
    // YOU SURE?" (2007, 86), a client 1537, 86; NO first, over the results.
    // YES leaves the race (Command::Leave after the closedown), NO goes back
    // to them (Command::Resume).
    void askLeaveLan(const input::Actions& ui);

    // PAUSE in a race: CLICK, hud_pause with CONTINUE selected. `ui`: the
    // keys down now wait to be let go (the ESC that paused is not a BACK).
    // Split screen (docs/formats/split-screen.md, "Pause"): `players` 2,
    // `player` the one who paused (0, 1): "Player  n" shown, and player
    // 2's menu has no RESTART; `second` player 2's menu keys.
    void open(const input::Actions& ui, int players = 1, int player = 0, const input::Actions* second = nullptr);
    // The replay's EXIT: "Quit Replay?" over the stopped replay, NO first.
    void askQuitReplay(const input::Actions& ui);
    // A LAN race whose host is gone (docs/formats/front-end.md, "LAN"):
    // `text` with CONTINUE, over hud_pause when `overPause` (the host fell
    // silent) or over the race (it left); CONTINUE leaves the race.
    void tellAndLeave(const input::Actions& ui, const std::string& text, bool overPause);
    // "A network error has occurred." (1678) with CONTINUE, over hud_pause
    // when `overPause` (the player's race not finished); CONTINUE leaves the
    // race.
    void tellNetworkError(const input::Actions& ui, bool overPause);
    // That box is up, or the way out after it.
    bool tellingNetworkError() const { return asking_ == Asking::NetworkError || leavingNetworkError_; }
    // That box, or the way out after it, is up.
    bool tellingHostGone() const { return asking_ == Asking::HostGone || leavingHostGone_; }

    // Something of it is up: the race stays frozen.
    bool frozen() const { return state_ != State::Closed && state_ != State::FadeIn; }
    // The race's HUD is drawn under it: not under the pause menu (the game
    // closes the driving HUD) or a black screen; under "Quit Replay?" the
    // replay's stays.
    bool hudShown() const {
        return state_ == State::Closed || state_ == State::FadeIn || (state_ == State::Box && replay_);
    }

    // One frame of `seconds`. Resume: back to the race (CONTINUE, BACK, or
    // NO to "Quit Replay?"); Restart: the race again from its start, now
    // (the screen then fades in from black); Leave: back to the front end.
    enum class Command { None, Resume, Restart, Leave };
    // `second`: split screen's player 2's menu keys, which act on it too.
    Command update(const input::Actions& ui, float seconds, const input::Actions* second = nullptr);

    // A finger's tap at x, y (pixels of the layout area: the menus' screen)
    // on what is up: a row taken (or chosen, if it was), an option's arrow
    // stepped, a key prompt pressed (docs/port/touch.md). `promptAction`:
    // a prompt texture's UI action; `reach`: a finger's height (pixels).
    // Taken by the next update.
    void tap(float x, float y, const std::function<std::string(const std::string&)>& promptAction, float reach);
    // A swipe: a direction, as the pad's.
    void swipe(int dx, int dy);
    // The mouse moved to x, y with no button held: the row or button under
    // it taken (as the front end's hover).
    void hover(float x, float y, float reach);
    // A finger down on an options page's bar: held, set there and dragged
    // (as the front end's); true when it was a bar.
    bool pressBar(float x, float y, float reach);
    void dragBar(float x, float y);
    void releaseBar();
    // A finger down on a slider's - or +: moved while it stays (0.2 s at
    // least); true when it was one.
    bool pressHold(float x, float y, float reach);
    void releaseHold();

    // Over the race's frame (after its HUD).
    void draw(gfx::Device& device, float width, float height, float elapsed, float frameSeconds);

private:
    enum class State { Closed, Menu, Box, Loading, Closedown, FadeIn, Options, OptionsPage };
    enum class Asking { None, Restart, Abandon, NotYet, QuitReplay, HostGone, LeaveLan, NetworkError };
    void ask(Asking what, const std::string& text, MsgBox::Choices choices);
    void renameQuit();  // a LAN client's ABANDON RACE: Leave Session
    // A notice with CONTINUE that leaves the race (over hud_pause or alone).
    void tell(const input::Actions& ui, Asking what, const std::string& text, bool overPause);
    std::string lines(std::initializer_list<int> ids) const;
    Command step(frontend::UiCode code);  // one game frame (1/60 s)
    Command stepMenu(frontend::UiCode code, float seconds);
    void showPause();  // hud_pause (again), CONTINUE selected
    void openOptions();
    void stepOptions(frontend::UiCode code);
    void openPage(const std::string& window, const std::string& kind);
    void stepPage(frontend::UiCode code);
    Command answered(MsgBox::Answer answer);

    gfx::Device& device_;
    ScreenSettings settings_;
    std::vector<std::string> strings_;
    std::string notYet_;
    frontend::UiSounds sounds_;
    frontend::Navigator navigator_;  // the menus' remembered selections
    MoviePlayer movies_;             // (none of its windows plays one)
    UiKeyReader keys_, secondKeys_;
    int pausedBy_ = 0;           // the player whose pause the window was made for
    int players_ = 1;            // split screen: 2
    int selectedBy_ = 0;         // the player whose SELECT came last (split screen's GAME page)
    int optionsFor_ = -1;        // the player paused when the OPTIONS list was made
    void makePause(int player);  // hud_pause, as player `player` sees it
    frontend::UiInput input_;
    frontend::UiKeys latched_;  // this frame's presses, until a step takes them
    frontend::UiKeys touched_;  // tap() and swipe()'s, for the next update
    std::deque<frontend::UiCode> swipes_;  // a drag's steps not yet given
    // What was up last step and how long it still settles: a tap within
    // 0.25 s of a change is let go (a quick second tap must not choose on
    // the page the first one opened).
    const void* shownUp_ = nullptr;
    int shownState_ = -1;
    float settle_ = 0;
    bool holding_ = false;  // a finger still on a slider's - or + (pressHold)
    float heldFor_ = 0;     // ... how long so far
    int hold_ = 0;              // a slider's - or + tapped: held that way...
    float holdSeconds_ = 0.0f;  // ... this long yet
    // A tap's row or button (or a box's answer: no window) to choose once shown.
    FrontEndWindow::PointerOutcome later_;
    FrontEndWindow* laterWindow_ = nullptr;
    bool laterActive_ = false, laterStepped_ = false, laterDrawn_ = false;
    void later(FrontEndWindow* w, const FrontEndWindow::PointerOutcome& o);
    FrontEndWindow* pointerWindow() const;  // the window a pointer works: the menu, OPTIONS or a page
    float pending_ = 0;         // seconds not yet stepped
    std::unique_ptr<FrontEndWindow> pause_, loading_, closedown_;
    std::unique_ptr<MsgBox> box_;
    bool leavingHostGone_ = false;      // the host-gone box answered: closing down
    bool leavingNetworkError_ = false;  // the network-error box answered: closing down
    int lan_ = 0;                       // a LAN race: 1 host, 2 client
    bool pinkSlip_ = false, forfeiting_ = false;
    std::unique_ptr<scene::UiScreen> fade_;  // closedown's black box, for the fade in
    OptionsHooks optionsHooks_;
    std::unique_ptr<OptionsScreens> options_;
    std::unique_ptr<FrontEndWindow> optionsBg_, optionsMenu_;       // made as first opened
    std::map<std::string, std::unique_ptr<FrontEndWindow>> pages_;  // by kind, made as first opened
    FrontEndWindow* page_ = nullptr;                                // the open page
    std::string pageKind_;                                          // its kind (OptionsAudio, ...)
    State state_ = State::Closed;
    Asking asking_ = Asking::None;
    bool replay_ = false;
    bool testDrive_ = false;  // the box is the replay's (no pause menu under it)
    int updates_ = 0;         // steps in a black screen (the game counts its updates)
    float timer_ = 0;         // seconds into the fade
};

} // namespace play
