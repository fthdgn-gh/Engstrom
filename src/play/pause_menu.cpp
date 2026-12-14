#include "play/pause_menu.h"

#include "core/log.h"
#include "core/text.h"

#include <algorithm>
#include <cstdlib>

namespace play {

namespace {

// english.txt lines of the boxes (docs/formats/race-hud.md, "The pause").
constexpr int kQuitRace = 84, kRestartRace = 85, kProgressLost = 1823, kAreYouSure = 86, kQuitReplay = 433;
// Its windows step at the game's frame, 1/60 s, whatever the display's
// rate. The game counts its screens' updates: PLEASE WAIT leaves on the
// 3rd, LOADING restarts the race on the 4th; the race then fades in from
// black over 1 s.
constexpr float kFrame = 1.0f / 60.0f;
constexpr int kClosedownUpdates = 3, kRestartUpdates = 4;
constexpr float kFadeIn = 1.0f;

constexpr size_t kPlayerLine = 167;  // english.txt "Player"
// english.txt 1537 "Leave game session?", 2008 "Leave Session".
constexpr int kLeaveGameSession = 1537, kEndRace = 2007;
// 1599 "Quitting will result in a race forfeit and loss of your car."
constexpr int kForfeitCar = 1599;
constexpr int kNetworkError = 1678;  // "A network error has occurred."
constexpr size_t kLeaveSession = 2008;

} // namespace

PauseMenu::PauseMenu(gfx::Device& device, const ScreenSettings& settings, std::vector<std::string> strings,
                     std::function<void(const std::string&)> sound, std::string notYet, OptionsHooks options)
    : device_(device),
      settings_(settings),
      strings_(std::move(strings)),
      notYet_(std::move(notYet)),
      sounds_([sound = std::move(sound)](const std::string& name) {
          if (sound) sound(name);
      }),
      movies_(device, settings.gameDir),
      optionsHooks_(std::move(options)) {
    if (optionsHooks_.options) {
        options_ = std::make_unique<OptionsScreens>(*optionsHooks_.options, strings_, [this] {
            if (optionsHooks_.changed) optionsHooks_.changed();
        });
        options_->setTouch(optionsHooks_.touch);
    }
    makePause(0);
    loading_ = std::make_unique<FrontEndWindow>(device_, settings_, "restart_race");
    closedown_ = std::make_unique<FrontEndWindow>(device_, settings_, "closedown");
    fade_ = std::make_unique<scene::UiScreen>(device_, settings_.gameDir, "closedown");
    fade_->setVisible("TEXT", false);
}

std::string PauseMenu::lines(std::initializer_list<int> ids) const {
    std::string out;
    for (const int id : ids) {
        if (id < 0 || size_t(id) >= strings_.size()) continue;
        if (!out.empty()) out += "\n";
        out += strings_[size_t(id)];
    }
    return out;
}

void PauseMenu::makePause(int player) {
    pause_ = std::make_unique<FrontEndWindow>(device_, settings_, "hud_pause");
    pausedBy_ = player;
    // Offline there are no FRIENDS and PLAYERS rows: the game erases them.
    pause_->eraseMenuItem("MENU", "friends");
    pause_->eraseMenuItem("MENU", "players");
    // Player 2's pause has no RESTART; a test drive none either.
    if (player > 0 || testDrive_ || lan_) pause_->eraseMenuItem("MENU", "restart");
    if (lan_ == 2) renameQuit();
    // One player: no player number (open() shows it); offline: no countdown.
    pause_->screen().setVisible("PLAYER", false);
    pause_->screen().setText("COUNTDOWN", "");
}

void PauseMenu::setTestDrive() {
    testDrive_ = true;
    pause_->eraseMenuItem("MENU", "restart");
}

void PauseMenu::tellNetworkError(const input::Actions& ui, bool overPause) {
    if (asking_ == Asking::NetworkError || asking_ == Asking::HostGone) return;
    tell(ui, Asking::NetworkError, lines({kNetworkError}), overPause);
    core::logInfo("race: a network error");
}

void PauseMenu::setLan(bool host) {
    lan_ = host ? 1 : 2;
    pause_->eraseMenuItem("MENU", "restart");
    if (!host) renameQuit();
}

void PauseMenu::renameQuit() {
    frontend::Menu* menu = pause_->menus().find("MENU");
    if (!menu || kLeaveSession >= strings_.size()) return;
    std::vector<frontend::MenuItem> items = menu->items();
    std::vector<std::string> captions;
    // (The captions are lines of the window's caption file; the screen
    // takes text. Leave Session is english.txt's.)
    for (const frontend::MenuItem& item : items) {
        captions.push_back(core::toLower(item.action) == "quit"
                               ? strings_[kLeaveSession]
                               : pause_->screen().caption(std::atoi(item.caption.c_str())));
    }
    pause_->screen().setMenuItems("MENU", captions);
    const int selected = menu->selected();
    menu->setItems(items);
    menu->select(selected);
}

void PauseMenu::askLeaveLan(const input::Actions& ui) {
    keys_.holdAll(ui);
    input_ = {};
    latched_ = {};
    touched_ = {};
    swipes_.clear();
    pending_ = 0.0f;
    replay_ = true;  // (the box alone, over the results)
    ask(Asking::LeaveLan, lines({lan_ == 2 ? kLeaveGameSession : kEndRace, kAreYouSure}), MsgBox::Choices::YesNo);
}

void PauseMenu::open(const input::Actions& ui, int players, int player, const input::Actions* second) {
    if (player != pausedBy_) makePause(player);
    touched_ = {};
    swipes_.clear();
    players_ = players;
    selectedBy_ = player;
    if (options_) options_->setSplitScreen(players > 1);
    if (players > 1) {
        // english.txt 167 "Player", then " " and " %d", as the game builds it.
        const std::string word = kPlayerLine < strings_.size() ? strings_[kPlayerLine] : "Player";
        pause_->screen().setText("PLAYER", word + "  " + std::to_string(player + 1));
        pause_->screen().setVisible("PLAYER", true);
    }
    sounds_.play("CLICK");
    keys_.holdAll(ui);
    if (second) secondKeys_.holdAll(*second);
    input_ = {};
    latched_ = {};
    pending_ = 0.0f;
    replay_ = false;
    showPause();
    core::logInfo("race: paused");
}

void PauseMenu::showPause() {
    pause_->opened(navigator_);
    if (frontend::Menu* menu = pause_->menus().find("MENU")) menu->select(0);  // CONTINUE
    state_ = State::Menu;
}

// OPTIONS takes the pause's place: its backdrop with the OPTIONS list on it,
// and a page in the list's place; DONE or BACK on the list is the pause
// again, CONTINUE selected (docs/formats/race-hud.md, "The pause").
void PauseMenu::openOptions() {
    if (!optionsBg_) optionsBg_ = std::make_unique<FrontEndWindow>(device_, settings_, "opts_ingame_bg");
    // Split screen: the list has no VOICE when player 2 paused
    // (docs/formats/split-screen.md, "Pause"); made again for the other player.
    const int forPlayer = players_ > 1 ? pausedBy_ : 0;
    if (!optionsMenu_ || optionsFor_ != forPlayer) {
        optionsMenu_ = std::make_unique<FrontEndWindow>(device_, settings_, "opts_ingame_menu");
        options_->openMenu(*optionsMenu_, true, forPlayer != 1, forPlayer == 1 && optionsHooks_.secondControls);
        optionsFor_ = forPlayer;
    }
    optionsBg_->opened(navigator_);
    optionsMenu_->opened(navigator_);
    state_ = State::Options;
}

void PauseMenu::stepOptions(frontend::UiCode code) {
    const frontend::Menu::Step m = optionsMenu_->step(code, kFrame);
    if (m.moved) sounds_.play("SELECT");
    for (int i = 0; i < m.swooshes; ++i) sounds_.play("SWOOSH");
    if (code == frontend::UiCode::Back) {
        optionsMenu_->closing(navigator_);
        showPause();
        return;
    }
    if (code != frontend::UiCode::Select) return;
    const frontend::Menu* menu = optionsMenu_->menus().find("MENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    if (!item) return;
    sounds_.play("CLICK");
    // The race has its own AUDIO and GAME windows; the others are the
    // front end's.
    const std::string action = core::toLower(item->action);
    if (action == "audio") openPage("opts_ingame_audio", "OptionsAudio");
    // Split screen: GAME is the page of the player who pressed SELECT;
    // player 2's has DONE alone on PC (its VIBRATION row hidden).
    if (action == "game" && players_ > 1 && selectedBy_ == 1) {
        openPage("opts_ingame_game_ply2", "OptionsGameSecond");
    } else if (action == "game") {
        openPage("opts_ingame_game", "OptionsGame");
    }
    if (action == "graph") openPage("opts_graphics", "OptionsGraphics");
    if (action == "touch") openPage("opts_graphics", "OptionsTouch");
    if (action == "wheel") openPage("opts_wheel_dx9", "OptionsWheel");
    if (action == "voice") openPage("opts_voice", "OptionsVoice");
    if (action == "control" && optionsHooks_.secondControls) openPage("opts_ctl_pc", "Controls2");
    if (action == "done") {
        optionsMenu_->closing(navigator_);
        showPause();
    }
}

void PauseMenu::openPage(const std::string& window, const std::string& kind) {
    std::unique_ptr<FrontEndWindow>& w = pages_[kind];  // (TOUCH lays GRAPHICS' window out its own way)
    if (!w) w = std::make_unique<FrontEndWindow>(device_, settings_, window);
    optionsMenu_->closing(navigator_);
    page_ = w.get();
    pageKind_ = kind;
    page_->opened(navigator_);
    if (kind == "OptionsGameSecond") {
        for (const assets::UiElement& e : page_->screen().window().elements) {
            if (e.id.find("VIB") != std::string::npos) page_->screen().setVisible(e.id, false);
        }
    } else if (kind == "Controls2") {
        optionsHooks_.secondControls->open(*page_);
    } else {
        options_->openPage(kind, *page_);
    }
    state_ = State::OptionsPage;
}

void PauseMenu::stepPage(frontend::UiCode code) {
    page_->step(code, kFrame);  // (its transitions)
    OptionsScreens::Result r = OptionsScreens::Result::None;
    if (pageKind_ == "Controls2") {
        // Player 2's controls: DONE keeps them (their profile's), BACK not.
        const ControlsScreen::Result c = optionsHooks_.secondControls->step(*page_, code, sounds_, kFrame);
        if (c == ControlsScreen::Result::None) return;
        if (c == ControlsScreen::Result::Done) {
            if (optionsHooks_.save) optionsHooks_.save();  // (without a driver: the options keep the preset)
            if (optionsHooks_.secondControlsSaved) optionsHooks_.secondControlsSaved();
        }
        page_->closing(navigator_);
        optionsMenu_->opened(navigator_);
        state_ = State::Options;
        return;
    }
    if (pageKind_ == "OptionsGameSecond") {
        // DONE alone: SELECT or BACK leaves it.
        if (code == frontend::UiCode::Select || code == frontend::UiCode::Back) {
            sounds_.play("CLICK");
            r = OptionsScreens::Result::Done;
        }
    } else {
        r = options_->stepPage(pageKind_, *page_, code, latched_, kFrame, sounds_);
    }
    if (r == OptionsScreens::Result::None) return;
    if (r == OptionsScreens::Result::Songs) {  // no song list in a race
        sounds_.play("NO");
        return;
    }
    // Left: the options kept (the port's settings file), the list again.
    page_->closing(navigator_);
    if (optionsHooks_.save) optionsHooks_.save();
    optionsMenu_->opened(navigator_);
    state_ = State::Options;
}

void PauseMenu::askQuitReplay(const input::Actions& ui) {
    keys_.holdAll(ui);
    input_ = {};
    latched_ = {};
    touched_ = {};
    swipes_.clear();
    pending_ = 0.0f;
    replay_ = true;
    ask(Asking::QuitReplay, lines({kQuitReplay}), MsgBox::Choices::YesNo);
}

void PauseMenu::tellAndLeave(const input::Actions& ui, const std::string& text, bool overPause) {
    if (asking_ == Asking::HostGone || tellingNetworkError()) return;
    tell(ui, Asking::HostGone, text, overPause);
    core::logInfo("race: the LAN game's host is gone");
}

void PauseMenu::tell(const input::Actions& ui, Asking what, const std::string& text, bool overPause) {
    keys_.holdAll(ui);
    input_ = {};
    latched_ = {};
    touched_ = {};
    swipes_.clear();
    pending_ = 0.0f;
    replay_ = !overPause;  // (as the replay's question: the box alone)
    if (overPause) {
        if (pausedBy_ != 0) makePause(0);
        showPause();
    }
    ask(what, text, MsgBox::Choices::Ok);
}

void PauseMenu::ask(Asking what, const std::string& text, MsgBox::Choices choices) {
    box_ = std::make_unique<MsgBox>(device_, settings_, text, choices, navigator_);
    asking_ = what;
    state_ = State::Box;
}

PauseMenu::Command PauseMenu::update(const input::Actions& ui, float seconds, const input::Actions* second) {
    if (state_ == State::Closed) return Command::None;
    // Presses wait for the next step, so none is lost on a frame without
    // one; directions are as held now. Split screen: either player's.
    frontend::UiKeys keys = keys_.read(ui);
    if (keys.select || keys.start) selectedBy_ = 0;
    // Player 2's CONTROLS page: their keys alone (player 1's ENTER is not
    // theirs to press).
    if (second && state_ == State::OptionsPage && pageKind_ == "Controls2") keys = {};
    if (second) {
        const frontend::UiKeys k = secondKeys_.read(*second);
        if ((k.select || k.start) && !keys.select && !keys.start) selectedBy_ = 1;
        keys.left = keys.left || k.left, keys.right = keys.right || k.right;
        keys.up = keys.up || k.up, keys.down = keys.down || k.down;
        keys.start = keys.start || k.start, keys.select = keys.select || k.select, keys.back = keys.back || k.back;
        for (size_t i = 0; i < keys.extra.size(); ++i) keys.extra[i] = keys.extra[i] || k.extra[i];
    }
    latched_.left = keys.left || touched_.left, latched_.right = keys.right || touched_.right;
    latched_.up = keys.up || touched_.up, latched_.down = keys.down || touched_.down;
    latched_.start = latched_.start || keys.start || touched_.start;
    latched_.select = latched_.select || keys.select || touched_.select;
    latched_.back = latched_.back || keys.back || touched_.back;
    for (size_t i = 0; i < keys.extra.size(); ++i)
        latched_.extra[i] = latched_.extra[i] || keys.extra[i] || touched_.extra[i];
    pending_ += seconds;
    Command command = Command::None;
    while (pending_ >= kFrame && command == Command::None && state_ != State::Closed) {
        pending_ -= kFrame;
        sounds_.step(kFrame);
        if (pointerWindow() != shownUp_ || int(state_) != shownState_) {
            shownUp_ = pointerWindow(), shownState_ = int(state_);
            settle_ = 0.25f;
        } else {
            settle_ = std::max(0.0f, settle_ - kFrame);
        }
        if (holding_ && state_ != State::OptionsPage) holding_ = false, holdSeconds_ = 0.0f;
        if (holding_ || holdSeconds_ > 0.0f) {
            (hold_ < 0 ? latched_.left : latched_.right) = true;
            if (holding_) heldFor_ += kFrame;
            if (!holding_) holdSeconds_ -= kFrame;
        }
        // A tap's row, button or answer, taken and shown: now chosen.
        if (laterActive_) {
            if (laterDrawn_) {
                const bool still = laterWindow_ ? laterWindow_ == pointerWindow() && laterWindow_->stillTaken(later_)
                                                : state_ == State::Box;
                if (still) latched_.select = true;
                laterActive_ = false;
            } else {
                laterStepped_ = true;
            }
        }
        frontend::UiCode code = input_.step(latched_, kFrame);
        // A drag's steps: one a step, as moves (not a held key's repeat wait).
        if (code == frontend::UiCode::None && !swipes_.empty()) {
            code = swipes_.front();
            swipes_.pop_front();
        }
        command = step(code);
        latched_.start = latched_.select = latched_.back = false;
        latched_.extra = {};
        touched_ = {};  // (a tap's direction: one step)
    }
    if (state_ == State::Closed) pending_ = 0.0f;
    return command;
}

PauseMenu::Command PauseMenu::step(frontend::UiCode code) {
    switch (state_) {
        case State::Closed:
            return Command::None;
        case State::Menu:
            return stepMenu(code, kFrame);
        case State::Box:
            return answered(box_->step(code, kFrame, sounds_));
        case State::Loading:
            if (++updates_ < kRestartUpdates || loading_->transitions().running()) return Command::None;
            state_ = State::FadeIn;
            timer_ = 0.0f;
            core::logInfo("race: restarted");
            return Command::Restart;
        case State::Closedown:
            if (++updates_ < kClosedownUpdates) return Command::None;
            state_ = State::Closed;
            leavingHostGone_ = leavingNetworkError_ = false;
            core::logInfo("race: left");
            return Command::Leave;
        case State::FadeIn:
            timer_ += kFrame;
            if (timer_ >= kFadeIn) state_ = State::Closed;
            return Command::None;
        case State::Options:
            stepOptions(code);
            return Command::None;
        case State::OptionsPage:
            stepPage(code);
            return Command::None;
    }
    return Command::None;
}

PauseMenu::Command PauseMenu::stepMenu(frontend::UiCode code, float seconds) {
    const frontend::Menu::Step m = pause_->step(code, seconds);
    if (m.moved) sounds_.play("SELECT");
    for (int i = 0; i < m.swooshes; ++i) sounds_.play("SWOOSH");
    if (code == frontend::UiCode::Back) {
        state_ = State::Closed;
        core::logInfo("race: resumed");
        return Command::Resume;
    }
    if (code != frontend::UiCode::Select) return Command::None;
    const frontend::Menu* menu = pause_->menus().find("MENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    if (!item) return Command::None;
    sounds_.play("CLICK");
    const std::string action = core::toLower(item->action);
    if (action == "continue") {
        state_ = State::Closed;
        core::logInfo("race: resumed");
        return Command::Resume;
    }
    if (action == "restart")
        ask(Asking::Restart, lines({kRestartRace, kProgressLost, kAreYouSure}), MsgBox::Choices::YesNo);
    if (action == "quit")
        ask(Asking::Abandon,
            pinkSlip_    ? lines({kForfeitCar, kAreYouSure})
            : lan_ == 2  ? lines({kLeaveGameSession, kAreYouSure})
            : testDrive_ ? lines({kQuitRace, kAreYouSure})
                         : lines({kQuitRace, kProgressLost, kAreYouSure}),
            MsgBox::Choices::YesNo);
    if (action == "options") {
        if (options_) {
            openOptions();
        } else {
            ask(Asking::NotYet, notYet_, MsgBox::Choices::Ok);
        }
    }
    return Command::None;
}

PauseMenu::Command PauseMenu::answered(MsgBox::Answer answer) {
    if (answer == MsgBox::Answer::None) return Command::None;
    const Asking what = asking_;
    box_.reset();
    asking_ = Asking::None;
    const bool yes = answer == MsgBox::Answer::Yes;
    updates_ = 0;
    if (yes && what == Asking::Restart) {
        state_ = State::Loading;
        loading_->opened(navigator_);
        return Command::None;
    }
    leavingHostGone_ = what == Asking::HostGone;
    leavingNetworkError_ = what == Asking::NetworkError;
    forfeiting_ = yes && what == Asking::Abandon && pinkSlip_;
    if (what == Asking::HostGone || what == Asking::NetworkError ||
        (yes && (what == Asking::Abandon || what == Asking::QuitReplay || what == Asking::LeaveLan))) {
        state_ = State::Closedown;
        closedown_->opened(navigator_);
        return Command::None;
    }
    if (what == Asking::QuitReplay || what == Asking::LeaveLan) {  // NO: the replay or the results go on
        state_ = State::Closed;
        return Command::Resume;
    }
    state_ = State::Menu;  // NO, or the note's OK: the pause menu again
    return Command::None;
}

FrontEndWindow* PauseMenu::pointerWindow() const {
    return state_ == State::Menu          ? pause_.get()
           : state_ == State::Options     ? optionsMenu_.get()
           : state_ == State::OptionsPage ? page_
                                          : nullptr;
}

void PauseMenu::tap(float x, float y, const std::function<std::string(const std::string&)>& promptAction, float reach) {
    if (settle_ > 0.0f) return;  // (just changed: let go)
    frontend::UiKeys keys;
    if (state_ == State::Box && box_) {
        keys = box_->tap(x, y, promptAction, reach);
        // YES or NO taken by the tap: chosen once shown.
        if (keys.up || keys.down) later(nullptr, {});
    } else {
        FrontEndWindow* w = pointerWindow();
        if (!w) return;
        FrontEndWindow::Touched t = w->touched(x, y, promptAction, reach);
        // The options' key prompts are their background's.
        if (t.row < 0 && t.action.empty() && t.arrow == 0 && t.button.empty() && optionsBg_ &&
            (state_ == State::Options || state_ == State::OptionsPage))
            t = optionsBg_->touched(x, y, promptAction, reach);
        const FrontEndWindow::PointerOutcome o = w->tap(t);
        keys = o.keys;
        if (o.moved) sounds_.play("SELECT");
        if (o.hold != 0) {
            // A slider's - or + moves it for a moment (as the menus' do).
            hold_ = o.hold;
            holdSeconds_ = 0.2f;
        }
        if (o.selectLater) later(w, o);
    }
    touched_.left = touched_.left || keys.left, touched_.right = touched_.right || keys.right;
    touched_.up = touched_.up || keys.up, touched_.down = touched_.down || keys.down;
    touched_.start = touched_.start || keys.start, touched_.select = touched_.select || keys.select;
    touched_.back = touched_.back || keys.back;
    for (size_t i = 0; i < keys.extra.size(); ++i) touched_.extra[i] = touched_.extra[i] || keys.extra[i];
}

void PauseMenu::later(FrontEndWindow* w, const FrontEndWindow::PointerOutcome& o) {
    later_ = o;
    laterWindow_ = w;
    laterActive_ = true;
    laterStepped_ = laterDrawn_ = false;
}

void PauseMenu::hover(float x, float y, float reach) {
    if (state_ == State::Box) return;
    FrontEndWindow* w = pointerWindow();
    if (!w || w->transitions().running()) return;
    const auto none = [](const std::string&) { return std::string(); };
    if (w->hover(w->touched(x, y, none, reach))) sounds_.play("SELECT");
}

bool PauseMenu::pressBar(float x, float y, float reach) {
    releaseBar();
    if (state_ != State::OptionsPage) return false;
    FrontEndWindow* w = pointerWindow();
    if (!w || w->transitions().running()) return false;
    const auto none = [](const std::string&) { return std::string(); };
    return w->pressBar(w->touched(x, y, none, reach), x, y);
}

bool PauseMenu::pressHold(float x, float y, float reach) {
    releaseHold();
    if (state_ != State::OptionsPage) return false;
    FrontEndWindow* w = pointerWindow();
    if (!w || w->transitions().running()) return false;
    const auto none = [](const std::string&) { return std::string(); };
    const FrontEndWindow::Touched t = w->touched(x, y, none, reach);
    if (!t.slider || t.arrow == 0) return false;
    if (w->tap(t).moved) sounds_.play("SELECT");  // (its row or button taken; the hold moves it)
    hold_ = t.arrow, holding_ = true, heldFor_ = 0.0f;
    return true;
}

void PauseMenu::releaseHold() {
    if (!holding_) return;
    holding_ = false;
    holdSeconds_ = std::max(0.0f, 0.2f - heldFor_);  // (a tap: 0.2 s in all)
}

void PauseMenu::dragBar(float x, float y) {
    if (FrontEndWindow* w = pointerWindow(); w && w->dragBar(x, y)) sounds_.play("SELECT");  // (a tick a block)
}

void PauseMenu::releaseBar() {
    if (FrontEndWindow* w = pointerWindow()) w->releaseBar();
}

void PauseMenu::swipe(int dx, int dy) {
    using C = frontend::UiCode;
    if (swipes_.size() < 8) swipes_.push_back(dx < 0 ? C::Left : dx > 0 ? C::Right : dy < 0 ? C::Up : C::Down);
}

void PauseMenu::draw(gfx::Device& device, float width, float height, float elapsed, float frameSeconds) {
    if (laterActive_ && laterStepped_) laterDrawn_ = true;
    switch (state_) {
        case State::Closed:
            return;
        case State::Menu:
        case State::Box:
            if (!replay_) {
                pause_->screen().setFramesOnly(box_ != nullptr);
                pause_->draw(device, movies_, width, height, elapsed, frameSeconds);
            }
            if (box_) box_->draw(device, movies_, width, height, elapsed, frameSeconds);
            return;
        case State::Loading:
            loading_->draw(device, movies_, width, height, elapsed, frameSeconds);
            return;
        case State::Closedown:
            closedown_->draw(device, movies_, width, height, elapsed, frameSeconds);
            return;
        case State::Options:
        case State::OptionsPage:
            optionsBg_->draw(device, movies_, width, height, elapsed, frameSeconds);
            if (state_ == State::Options) {
                optionsMenu_->draw(device, movies_, width, height, elapsed, frameSeconds);
            } else {
                page_->draw(device, movies_, width, height, elapsed, frameSeconds);
            }
            return;
        case State::FadeIn: {
            const float alpha = std::max(0.0f, 1.0f - timer_ / kFadeIn);
            std::vector<scene::UiScreen::ElementLook> looks(fade_->window().elements.size());
            for (auto& look : looks) look.alpha = alpha;
            fade_->setLooks(std::move(looks));
            fade_->draw(device, width, height, elapsed);
            return;
        }
    }
}

} // namespace play
