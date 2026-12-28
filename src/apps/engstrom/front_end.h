#pragma once

// The game's front end: the windows open, what each kind of screen does
// with the input, the message boxes, the sounds and the music, driven by the
// flow file (config/frontend.toml). docs/port/frontend.md; what the game does:
// docs/formats/front-end.md.

#include "arcade_screens.h"
#include "assets/frontend/challenge_series.h"
#include "assets/frontend/languages.h"
#include "career_advice_screen.h"
#include "career_after_race.h"
#include "career_bet_scene.h"
#include "career_car_menu.h"
#include "career_car_spec.h"
#include "career_dealer.h"
#include "career_dyno_screen.h"
#include "career_event_screens.h"
#include "career_flyby.h"
#include "career_garage_preview.h"
#include "career_gridwalk.h"
#include "career_host_screens.h"
#include "career_info_screens.h"
#include "career_paint_shop.h"
#include "career_parts_shop.h"
#include "career_phone_screens.h"
#include "career_scheme_screen.h"
#include "career_screens.h"
#include "career_styling_shop.h"
#include "career_test_drive_scene.h"
#include "career_tuning_shop.h"
#include "custom_screens.h"
#include "extras_screens.h"
#include "frontend/flow.h"
#include "frontend/navigator.h"
#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/options/options.h"
#include "input/actions.h"
#include "input/split_seats.h"
#include "lan_screens.h"
#include "online_career_setup.h"
#include "online_screens.h"
#include "play/controls_screen.h"
#include "play/front_end_audio.h"
#include "play/front_end_window.h"
#include "play/mods_screen.h"
#include "play/movie_player.h"
#include "play/msg_box.h"
#include "play/music_player.h"
#include "play/options_screens.h"
#include "play/screen_fade.h"
#include "play/screen_settings.h"
#include "play/soundtrack_screen.h"
#include "play/ui_keys.h"
#include "profile_screens.h"

#include <array>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace engstrom {

class FrontEnd {
public:
    // `options`: the player's (the OPTIONS pages change them, and the
    // front end's sound follows them).
    // `saveOptions` keeps them (as an options page is left).
    FrontEnd(gfx::Device& device, const play::ScreenSettings& settings, frontend::Flow flow,
             std::vector<std::string> strings, const std::string& first, game::Options& options,
             std::function<void()> saveOptions);

    // One step of the front end (1/60 s): this step's input code, the
    // directions held now (the options' sliders), and whether any key,
    // button or pad button was pressed (or is held).
    void step(frontend::UiCode code, const frontend::UiKeys& held, bool anyPressed, bool anyHeld, float seconds);
    void draw(gfx::Device& device, float width, float height, float seconds, float frameSeconds);
    bool quit() const { return quit_; }
    // The MODS screen changed the mods: the game is read again (main.cpp's
    // session ends; the next one opens on the main menu).
    bool modsChanged() const { return modsChanged_; }
    // A tap at x, y (in the pixels the front end is drawn at;
    // docs/port/touch.md): on a menu's row, that row is chosen as a move
    // would (the next step's); else the keys it stands for, to add to the
    // next step's: the selected row's SELECT, a horizontal menu's LEFT or
    // RIGHT, a key prompt's key. `promptAction` and `reach`: as
    // play::FrontEndWindow::touched takes them.
    frontend::UiKeys tap(float x, float y, const std::function<std::string(const std::string&)>& promptAction,
                         float reach);
    // The mouse moved to x, y (no button held): the row or button under it
    // taken, as a move would (docs/port/touch.md, "Mouse").
    void hover(float x, float y, float reach);
    // A finger (or the left button) down at x, y: on a bar (a meter, a
    // slider, a colour chart), the bar is held and set there, and true
    // (that finger then gives no tap or swipe); its moves drag it until it
    // is let go. On a car's view (play::ShowroomView) where nothing else
    // is, its moves turn the view. `height`: the screen's (pixels).
    bool pressBar(float x, float y, float reach, float height);
    void dragBar(float x, float y);
    void releaseBar();
    // A finger down on a slider's - or +: its row or button taken and the
    // slider moved while the finger stays (0.2 s at least, a tap's 10 %);
    // true when it was one (that finger then gives no tap or swipe).
    bool pressHold(float x, float y, float reach);
    void releaseHold();

    // A race to run: its loading screen is up (the app loads and runs it,
    // then calls raceEnded).
    const game::RaceSpec* raceWanted() const {
        if (!raceWanted_) return nullptr;
        if (lanRace_) return lan_.race();
        if (testDrive_) return &testDrive_->spec;
        if (careerRace_) return events_.race() ? &events_.race()->spec : nullptr;
        return customRace_ ? custom_.race() : wantedSpec_ ? &*wantedSpec_ : nullptr;
    }
    // A career race's cars and their dress (null for other races).
    const std::vector<game::RaceEntry>* raceEntries() const {
        if (lanRace_) return &lan_.entries();
        if (testDrive_) return &testDrive_->entries;
        return careerRace_ && events_.race() ? &events_.race()->entries : nullptr;
    }
    const std::vector<assets::CarLook>* raceLooks() const {
        if (lanRace_) return &lan_.looks();
        if (testDrive_) return &testDrive_->looks;
        return careerRace_ && events_.race() ? &events_.race()->looks : nullptr;
    }
    // The championship the race is one of (null: none), and as such a race is
    // left, before careerRaceEnded and raceEnded, each car's place in it
    // (none: abandoned).
    const game::Championship* championship() const {
        if (!raceWanted_ || lanRace_ || testDrive_) return nullptr;
        return careerRace_ ? events_.championship() : customRace_ ? custom_.championship() : nullptr;
    }
    void championshipRaceEnded(const std::vector<int>& places) {
        if (careerRace_)
            events_.championshipPlaces(places);
        else
            nextCustomRace_ = custom_.championshipRaceEnded(places);
    }
    bool careerRaceRunning() const { return raceWanted_ && careerRace_; }
    // The LAN game (docs/formats/front-end.md, "LAN"): its network while the
    // LAN menus or a LAN race are up, for the app to drive every frame, and
    // its events back (the race's notices are the race's); a LAN race's
    // session and its cars' players in the race's order.
    LanGame* lanGame() { return lan_.game(); }
    void lanEvents(const std::vector<net::lan::SessionEvent>& events);
    void setLanPorts(const LanGame::Ports& ports) { lan_.setPorts(ports); }
    // The online game (docs/formats/front-end.md, "Online"): the account in
    // the profile in use, the servers' domain, (testing) every server at one
    // address; each frame, its login and matchmaking.
    void setOnlineAccountStore(OnlineScreens::AccountStore store) {
        online_.setAccountStore(std::move(store));
        online_.setCareer([this] { return career_.onlineCareer(); });
    }
    void setOnlineDomain(std::string domain, std::function<void(const std::string&)> saved) {
        online_.setDomain(std::move(domain), std::move(saved));
    }
    void setOnlineServersAt(uint32_t ip) { online_.setEveryServerAt(ip); }
    void onlineUpdate(float seconds);
    net::lan::LanSession* lanRaceSession() { return raceWanted_ && lanRace_ ? lan_.session() : nullptr; }
    const std::vector<std::pair<uint32_t, uint32_t>>& lanRaceCars() const { return lan_.cars(); }
    bool lanCarsCollide() const { return online_.carsCollide(); }
    bool lanPinkSlip() const { return careerSetUp_.staked(); }
    OnlineScreens& online() { return online_; }
    // Split screen (docs/formats/split-screen.md): the devices each frame
    // (SPLITSCREEN's grey, player 2's PRESS START), the UI maps the players'
    // menus read, and, for a split-screen race, the players' seats.
    void setDevices(const platform::Devices* devices) { devices_ = devices; }
    void setUiControls(std::function<std::vector<input::ActionMap>()> controls) { uiControls_ = std::move(controls); }
    // Where the system arranges the controllers (the Switch's Joy-Con pair):
    // SPLITSCREEN asks for two players' (false: it stays), leaving MULTIPLAY
    // gives them back to one (platform::Window::arrangeControllers).
    void setControllerArranger(std::function<bool(int)> arrange, std::function<void()> rejoin) {
        arrange_ = std::move(arrange);
        rejoin_ = std::move(rejoin);
    }
    std::optional<std::pair<input::Seat, input::Seat>> raceSeats() const {
        if (!raceWanted_ || !customRace_ || custom_.players() < 2 || splitPad_ < 0 || !devices_) return std::nullopt;
        return input::splitSeats(*devices_, splitPad_);
    }
    bool testDriveRunning() const { return raceWanted_ && testDrive_ != nullptr; }
    // A test drive left: the car keeps its wear and what is left in its
    // nitro tank (docs/formats/career.md, "Test drive").
    void testDriveEnded(float tyreWear, float brakeWear, float nitroTank);
    // A career race's player car's body damage as it starts (0 for other races).
    float raceBodyDamage() const {
        return careerRace_ && !testDrive_ && events_.race() ? events_.race()->playerBodyDamage : 0.0f;
    }
    // A watched career race: the entry the camera follows first.
    int raceSpectated() const { return careerRace_ ? events_.spectated() : 0; }
    // The window on top (testing: --keys until:).
    std::string screen() const { return navigator_.top(); }
    bool messageUp() const { return navigator_.message() != nullptr; }
    // (Testing: --keys) a script's command: `event`, the calendar's
    // highlight on the next event to race; `start`, the grid walk's focus
    // on START RACE; `arcade:<n>`, on the race list, arcade race n run (not
    // judged: the profile's progress stays as it was); `challenge:<id>`, on
    // a list of the mods' series, that challenge or race (judged and saved).
    void scriptCommand(const std::string& command);
    // A career race left: every car's finish and the knocks against each
    // crew (before raceEnded).
    void careerRaceEnded(const std::vector<game::career::DriverFinish>& finishes, const std::array<int, 9>& contacts,
                         float showOffScore, bool challengePassed,
                         const std::vector<game::RaceSession::Standing>& beforeFinish, float beforeFinishTime) {
        events_.raceEnded(finishes, contacts, showOffScore, challengePassed, beforeFinish, beforeFinishTime);
    }
    // A career race's respect (its HUD readout and finish lines; null: none).
    std::shared_ptr<game::RespectFeed> raceRespect() const {
        return careerRace_ && !testDrive_ ? events_.respect() : nullptr;
    }
    // Back from the race: the arcade judges it and the front end goes on
    // (the loading screen again, then the race list, or the arcade results
    // when it brought news; the menu music starts again with them).
    void raceEnded(const std::vector<game::ArcadeProgress::Result>& results);
    // Back from the attract demo: the title screen again.
    void attractEnded() { opened(navigator_.top()); }
    // A UI sound by name (a race's menus play theirs through it).
    void playSound(const std::string& name) { audio_.play(name); }
    // A message of the flow file as its box shows it (empty: none).
    std::string messageText(const std::string& name) const {
        const frontend::Flow::Entry* m = flow_.message(name);
        return m ? text(*m) : std::string();
    }
    void startMusic() { audio_.startMusic(); }
    void stopMusic() { audio_.stopMusic(); }
    // A race is loading: the screens' car models and the closed windows
    // (their textures, built again as they next open) go, so the race has
    // the room (the Vita's heap ran out, its video memory filled).
    void releaseForRace();
    // The options changed elsewhere (a race's pause): its volumes follow.
    void optionsChanged() {
        audio_.setVolumes(options_.music, options_.sfx);
        audio_.setSpeechVolume(options_.speech);
    }
    // The CONTROLS page (the app makes it: it needs the devices and files).
    void setControlsScreen(play::ControlsScreen* screen) { controls_ = screen; }
    // The profile manager (`driver`): the profiles (the game's and
    // Engstrom's), the one last chosen, and what it does with them.
    struct ProfileActions {
        std::function<std::vector<std::string>()> names;
        std::function<bool(const std::string&)> load;  // read and taken up; false: it could not be read
        std::function<bool(const std::string&)> exists;
        // CREATE NEW DRIVER's: the name, the crew's name, logo and phone, the
        // fresh arcade progress and the new career section; taken up as the
        // profile in use.
        std::function<bool(const std::string&, const std::string&, int, int, const assets::ArcadeSave&,
                           const std::vector<uint8_t>&)>
            create;
        std::function<bool(const std::string&)> remove;  // DELETE
    };
    void setProfiles(ProfileActions actions, std::string chosen) {
        profileActions_ = std::move(actions);
        chosenProfile_ = std::move(chosen);
        profiles_ = profileActions_.names ? profileActions_.names() : std::vector<std::string>{};
    }
    // A key typed (the name keyboard): a character, '\b' backspace, or '\n'
    // (the system keyboard's Enter: DONE).
    void type(char c);
    // Whether a text is being entered (the name keyboard on top, no message
    // over it), whether it shows as stars, and where its text was last drawn
    // (x, y, width, height in the menus' pixels; width 0: not yet).
    struct TextEntry {
        bool open = false, password = false;
        std::array<float, 4> place{};
    };
    TextEntry textEntry() const;
    // Where the lap records are read from now (the HI-SCORES viewer).
    void setRecordsPath(std::function<std::string()> path) { recordsPath_ = std::move(path); }
    // Where the arcade progress goes after an arcade race (the chosen
    // profile's Engstrom copy); not set: nowhere.
    // (False: it could not be written, or there is no profile in use.)
    void setSaveProgress(std::function<bool(const assets::ArcadeSave&)> save) { saveProgress_ = std::move(save); }
    // The profile in use's career (read as CAREER is chosen, saved as it is
    // left; docs/formats/career.md).
    void setCareerProfile(CareerScreens::Profile profile) { career_.setProfile(std::move(profile)); }
    // The player's arcade progress from the original game's profile.
    void loadArcadeSave(const assets::ArcadeSave& save);
    // The mods' series' progress, by their section of the driver's
    // engstrom.dat: the ids won; `save` keeps them after each win.
    static constexpr const char* kChallengeSection = "ChallengeSeries";
    static constexpr const char* kArcadeSeriesSection = "ArcadeSeries";
    void setSeriesWon(const std::string& section, const std::vector<std::string>& won) {
        if (section != kArcadeSeriesSection) return challenges_.setChallengesWon(won);
        for (const auto& list : modArcades_) list->setChallengesWon(won);
    }
    void setSaveSeries(std::function<bool(const std::string& section, const std::vector<std::string>& won)> save) {
        saveSeries_ = std::move(save);
    }
    // OPTIONS' DISPLAY: how the app changes the window (size, full screen,
    // the widescreen lenses), and the desktop's size the page offers.
    // `changeable`: false on a device that always draws its whole screen (no
    // DISPLAY page).
    void setDisplay(std::function<void(const game::Options&)> apply, int desktopWidth, int desktopHeight,
                    bool changeable) {
        applyDisplay_ = std::move(apply);
        optionsScreens_.setDesktop(desktopWidth, desktopHeight);
        optionsScreens_.setDisplayChangeable(changeable);
    }
    // OPTIONS' TOUCH row: where the screen takes fingers.
    void setTouch(bool on) { optionsScreens_.setTouch(on); }
    // The prompts' device (docs/port/frontend.md, "Prompts"): with a pad,
    // the windows' captions that have a pad line take it (PRESS START).
    void setPromptPad(bool pad);
    // The screen is what the player uses (a phone's, till a key or a pad's
    // button is pressed): the captions that have a touch text take it
    // (TAP THE SCREEN), before a pad's.
    void setPromptTouch(bool touch);
    // The PC's Shift held, each frame (the name keyboard's case).
    void setShiftHeld(bool held);
    // The pad in use was disconnected (in the menus): "Please reconnect the
    // controller to controller port 1" (english.txt 1516), OK by any device.
    void controllerLost() { showMessage("controller_lost"); }
    // The languages the GAME page's LANGUAGE row offers.
    void setLanguages(std::vector<assets::Language> languages) { optionsScreens_.setLanguages(std::move(languages)); }
    // The soundtrack (the app's): the SOUNDTRACKS page ticks and auditions it.
    void setMusicPlayer(play::MusicPlayer* music) {
        music_ = music;
        songs_ = music ? std::make_unique<play::SoundtrackScreen>(options_, *music, audio_, strings_) : nullptr;
    }
    // The user folder's mods/: the main menu's MODS row and its screen
    // (none: no row).
    void setModsFolder(const std::string& modsDir, const std::string& portDir) {
        mods_ = modsDir.empty() ? nullptr : std::make_unique<play::ModsScreen>(modsDir, portDir, strings_);
    }
    // The mods stopped the game loading (`why`), and it runs without them:
    // said as the main menu opens.
    void modsFailed(std::string why) {
        modsNotice_ = std::move(why);
        modsNoticeDue_ = true;
    }

private:
    struct Screen {  // the state of the window's kind of screen
        float time = 0;
        float skipAt = -1;  // a key asked to skip: when (Movie)
        float movieLength = 0;
    };
    play::FrontEndWindow& window(const std::string& name);
    void opened(const std::string& name);
    void applyCaptions(const std::string& name);  // the flow's `captions` for the device in use
    void closed(const std::string& name);
    void stepScreen(const std::string& name, frontend::UiCode code, bool anyPressed, bool anyHeld, float seconds);
    void follow(const frontend::Flow::Route& route);
    void showMessage(const std::string& name);
    void closeMessage();  // the box up, gone without an answer (JOINING GAME... once the host answered)
    // The main menu's MODS row (Engstrom's), before QUIT; once.
    void addModsRow(play::FrontEndWindow& w);
    // A row of the port's own in the main menu, before row `at`.
    void addMenuRow(play::FrontEndWindow& w, size_t at, const std::string& action, const std::string& caption);
    // The arcade's lists or one of the mods': a flow window's `set`.
    void useSeriesOf(const frontend::Flow::Entry& e);
    void stepMessage(frontend::UiCode code, float seconds);
    std::string text(const frontend::Flow::Entry& message) const;
    // The options' language taken up: the text read again, the windows built
    // again (their captions); then the page's "language" route.
    void changeLanguage(const std::string& page);
    // The Show Off tutorial videos (`vid_tutorial`).
    bool saveArcadeProgress();
    void applyCheat(const std::string& effect);
    // The display options in `o` taken up now (the window, the lenses).
    void applyDisplay(const game::Options& o);
    void openProfiles(play::FrontEndWindow& w);
    void stepProfiles(play::FrontEndWindow& w, frontend::UiCode code);
    // CREATE NEW DRIVER's screens, and its save.
    void stepCreate(const std::string& name, const std::string& kind, frontend::UiCode code);
    void saveNewProfile();
    void askName(ProfileScreens::Entry entry, bool keepName = false);
    void readJetText();
    void openTutorial(play::FrontEndWindow& w);
    void playTutorial(play::FrontEndWindow& w, const std::string& item);
    void stepTutorial(play::FrontEndWindow& w, frontend::UiCode code);
    // A custom race screen's choice: its sound, its message, its route.
    void followCustom(const std::string& name, CustomScreens::Choice c);
    // The LAN game: what its screens ask; each step, the window the session's
    // stage wants, BACK's question, a client's keys taken.
    void followLan(const std::string& name, const LanScreens::Ask& ask);
    // The online game's: the same, and the keyboard for its fields.
    void followOnline(const std::string& name, const OnlineScreens::Ask& ask);
    frontend::UiCode stepLan(frontend::UiCode code);
    void addServerRow(play::FrontEndWindow& w);

    gfx::Device& device_;
    game::Options& options_;
    play::ScreenSettings settings_;
    frontend::Flow flow_;
    std::vector<std::string> strings_;  // english.txt
    std::string first_;                 // the window it began at
    frontend::Navigator navigator_;
    std::map<std::string, std::unique_ptr<play::FrontEndWindow>> windows_;  // built once, by lower-case name
    std::map<std::string, Screen> screens_;                                 // the open ones
    std::set<std::string> stale_;  // open windows to build again as they next open (a new language)
    std::unique_ptr<play::MsgBox> messageBox_;
    std::string messageName_;  // the flow's message on screen
    play::FrontEndAudio audio_;
    play::MoviePlayer movies_;
    ArcadeScreens arcade_;
    ArcadeScreens challenges_;  // the Challenge Series (docs/port/challenge-series.md)
    // The arcade series mods bring, a list for each main menu row, and the one
    // chosen (null: no mod has any; docs/port/arcade-series.md).
    std::vector<std::unique_ptr<ArcadeScreens>> modArcades_;
    ArcadeScreens* modArcade_ = nullptr;
    ArcadeScreens* series_ = &arcade_;  // the one its windows show
    CustomScreens custom_;
    LanScreens lan_;
    OnlineScreens online_;
    bool lanRace_ = false;  // the race wanted (or run) is the LAN game's
    // Split screen: the devices, the UI maps, player 2's pad (-1 none
    // claimed) and each player's menu input on split_selcar.
    const platform::Devices* devices_ = nullptr;
    std::function<bool(int)> arrange_;
    std::function<void()> rejoin_;
    std::function<std::vector<input::ActionMap>()> uiControls_;
    int splitPad_ = -1;
    std::array<std::unique_ptr<input::Actions>, 2> splitUi_;
    std::array<play::UiKeyReader, 2> splitKeys_;
    std::array<frontend::UiInput, 2> splitInput_;
    void splitPlayersInput();  // the players' actions for their seats now
    void stepSplitCar(play::FrontEndWindow& w);
    void greySplit(play::FrontEndWindow& w);  // SPLITSCREEN only with two devices
    // A flow route; split screen's own (split_<action>) first while two play.
    std::optional<frontend::Flow::Route> customRoute(const std::string& name, const std::string& action) const;
    game::LoadingTips loadingTips_{[] { return std::rand(); }};  // every loading screen's tip
    ExtrasScreens extras_;
    CareerScreens career_;
    CareerEventScreens events_;
    OnlineCareerSetUp careerSetUp_;  // the online career's drivers, cars and grid
    // The window a session's stage puts every machine on (an online career
    // game's race type and set-up windows its own).
    std::string sessionWindow() const;
    bool careerSession() const;
    void openCareerType(play::FrontEndWindow& w);
    void stepCareerType(play::FrontEndWindow& w, CustomScreens::Choice c);
    int careerTypeSent_ = -1;  // the race type the host sent last
    // An online pink slip's race, watched for its settling
    // (docs/formats/front-end.md, "Pink slips").
    struct PinkSlipWatch {
        bool hosting = false;
        bool finishedFirst = false;   // this machine's player first home
        bool leaverUnplaced = false;  // the opponent left not first home
        bool opponentQuit = false;    // ... by quitting (not a lost connection)
        bool hostLeft = false;
    } pinkWatch_;
    std::string stakeBox_;  // the result's box, for ONLINE (or the main menu) after a race left
    void watchStake(const std::vector<net::lan::SessionEvent>& events);
    game::career::StakeFacts stakeFacts() const;
    void settleStake(game::career::StakeResult result, const char* how);
    void settleStakeInLobby();
    void settleStakeOnLeave();
    CareerGridWalk gridWalk_;
    CareerAdviceScreen adviceScreen_;
    CareerBetScene betScene_;
    CareerAfterRace careerAfter_;
    CareerDealer dealer_;
    CareerCarMenu carMenu_;
    CareerDynoScreen dyno_;
    CareerTestDriveScene testDriveScene_;
    play::ScreenFade fade_;  // the black over every window
    CareerCarSpec carSpec_;
    CareerHostScreens host_;
    CareerPhoneScreens phone_;
    CareerInfoScreens info_;
    CareerFlyby flyby_;  // the career's opening
    CareerTuningShop shop_;
    CareerPartsShop parts_;
    CareerStylingShop styling_;
    CareerPaintShop paint_;
    CareerSchemeScreen scheme_;
    GaragePreview preview_;        // the workshop's car as the shops change it
    int careerBoxLine_ = 0;        // the line a career box shows (career_part_box)
    bool careerFromRace_ = false;  // back in the career from a race, until the hub opens
    // A car's TEST DRIVE: its race while it is wanted or run.
    std::unique_ptr<game::career::CareerRace> testDrive_;
    int testDriveCar_ = -1;  // its garage index
    // The car a car's menu opens on, and whether it came from the stats'
    // car collection (its leave goes back there).
    int carselCar_ = -1;
    bool carselFromStats_ = false;
    // While the player's phone is open the choose window is its purchase.
    bool careerPhoneOpen() { return phone_.phone() && phone_.phone()->state() == 1; }
    void stepPhone(const std::string& name, const std::string& kind, frontend::UiCode code, float seconds);
    // The hub's and the calendar's advice rules each update: where FOLLOW
    // ADVICE leads, and the advice that opens by itself. True when it moved on.
    bool stepAdvice(const std::string& name, const std::string& kind);
    void stepInfo(const std::string& name, const std::string& kind, frontend::UiCode code, float seconds);
    int repairBill_ = 0;  // the intro's, for its box
    // After the results (and the leader's scene): the summary, the respect
    // update, else the career saved and the hub.
    void careerNext(const std::string& from);
    void startCareerRace(const std::string& from);
    void openCareerLoading(play::FrontEndWindow& w);
    bool careerRace_ = false;         // the race wanted (or run) is a career event's
    bool careerSavePending_ = false;  // the SAVING... window writes the career too
    bool careerLeaving_ = false;      // the career is left once it has been saved
    bool calendarOpened_ = false;     // this career's calendar has been open (it keeps its week after)
    int meetingEvent_ = -1;           // the event slot the player went to
    ProfileScreens profileScreens_;
    std::optional<game::RaceSpec> wantedSpec_;  // the arcade race wanted, as it is run
    bool customRace_ = false;                   // the race wanted (or run) is a custom race's
    int scriptedRace_ = 0;                      // (testing) the arcade race `arcade:<n>` asked for
    bool arcadeTutorialAsked_ = false;          // VIEW SHOWOFF TUTORIAL? asked on this visit of the series list
    std::string tutorialReturn_;                // where the tutorial videos go back to
    std::vector<std::string> profiles_;         // the profile manager's list
    std::string chosenProfile_;
    ProfileActions profileActions_;
    std::string deleteName_;  // the profile DELETE asks about
    std::function<bool(const assets::ArcadeSave&)> saveProgress_;
    std::function<bool(const std::string&, const std::vector<std::string>&)> saveSeries_;
    bool promptPad_ = false;    // the prompts show a pad's buttons
    bool promptTouch_ = false;  // ... or the screen's (setPromptTouch)
    bool savePending_ = false;  // EXTRAS' SAVE: the write the SAVING... window does
    // An arcade win since the lists were last open: AUTOSAVING... over the
    // next one to open (the save itself was written as the race ended).
    bool arcadeAutosave_ = false;
    bool autosaveNotice_ = false;                       // the window up now is that notice, not a save
    std::optional<frontend::Flow::Route> afterNotice_;  // where the notice leads (the options' way out)
    std::function<void(const game::Options&)> applyDisplay_;
    game::Options displayBefore_;  // as the DISPLAY page opened: what NO (or no answer) goes back to
    float displayAsked_ = 0;       // seconds the keep question has been up
    std::function<std::string()> recordsPath_;
    std::vector<std::string> jetText_;              // jettext<letter>.txt by line (the save messages)
    std::optional<assets::ArcadeSave> arcadeSave_;  // the original game's profile's
    play::OptionsScreens optionsScreens_;
    play::ControlsScreen* controls_ = nullptr;
    std::unique_ptr<play::SoundtrackScreen> songs_;
    std::unique_ptr<play::ModsScreen> mods_;
    std::string modsNotice_;  // why the mods were not loaded (the message's detail)
    bool modsNoticeDue_ = false;
    bool lastMoved_ = false;   // this step's menus moved
    bool touchMoved_ = false;  // a tap chose a row: the next step's move
    // A tap on a slider's - or +: the direction held this long (s).
    frontend::UiKeys touchHold_;
    float touchHoldSeconds_ = 0.0f;
    bool touchHeld_ = false;       // ... a finger still on it (pressHold)
    float touchHeldFor_ = 0.0f;    // ... how long so far
    std::string touchHeldWindow_;  // ... on which window (another up: let go)
    // A tap's row or button taken now and chosen once drawn (its window's).
    play::FrontEndWindow::PointerOutcome later_;
    std::string laterWindow_;                           // "" none; kLaterMessage: the message box's YES / NO
    std::string kindOf(const std::string& name) const;  // a window's kind in the flow file (lower case)
    std::string barWindow_;                             // the window whose bar a finger holds
    bool turning_ = false;                              // ... no bar: a car's view it turns
    float turnX_ = 0, turnY_ = 0, turnHeight_ = 1;      // ... where it was last, the screen's height
    static constexpr const char* kLaterMessage = "\x01message";
    bool laterStepped_ = false, laterDrawn_ = false;
    std::function<void()> saveOptions_;
    frontend::UiKeys held_;  // this step's held directions
    frontend::UiSounds sounds_;
    bool quit_ = false;
    bool modsChanged_ = false;
    bool raceWanted_ = false;
    std::string stakeNote_;                           // its box's text
    bool nextCustomRace_ = false;                     // a championship's next race follows
    bool afterRace_ = false, afterRaceNews_ = false;  // back from a race: the loading screen, then on
    double clock_ = 0;                                // seconds of front end so far (the log)
    // What was up last step (the top window, or a message box) and since
    // when: a tap within kTapSettle of a change is let go (a quick second
    // tap must not choose on the screen the first one opened).
    std::string shownTop_;
    double shownSince_ = 0;
    static constexpr double kTapSettle = 0.25;
    // The workshop's soundtrack (docs/formats/career.md, "The workshop"):
    // the playlist instead of the menu music, its level (a share of MUSIC)
    // easing to its target on the 1/60 s clock.
    play::MusicPlayer* music_ = nullptr;
    float soundtrackLevel_ = 0, soundtrackTarget_ = 0;
    double soundtrackClock_ = 0;
    void switchToSoundtrack();
    void restoreMenuMusic();
    void stepSoundtrack(float seconds);
};

} // namespace engstrom
