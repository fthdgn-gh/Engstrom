#pragma once

// The online game's screens (docs/formats/front-end.md, "Online"): LOGON
// (`online_logon_gs`) with USE EXISTING PROFILE and CREATE PROFILE, and
// Engstrom's SERVER row (the servers' domain); the account forms
// (`online_connect_gs`, `online_create_gs`), whose SUBMIT logs in; ONLINE
// (`online_main`); MODE SELECT (`online_mode`); the arcade game's CREATE
// page (`online_arcade_create`), which hosts a game on the master's list
// and opens the LAN game's lobby. A login is needed for all of it, as in
// the original.

#include "assets/frontend/profile_save.h"
#include "frontend/button_focus.h"
#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "lan_screens.h"
#include "net/online/accounts.h"
#include "net/online/friends.h"
#include "net/online/online_login.h"
#include "net/online/online_network.h"
#include "net/online/online_play.h"
#include "net/online/online_stats.h"
#include "online_career_screens.h"
#include "play/front_end_window.h"
#include "scoreboard_screen.h"
#include "social_screens.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

namespace engstrom {

class OnlineScreens {
public:
    // The race's cars hit one another: false only in an online game with
    // COLLISION NO (a LAN game's cars always do).
    bool carsCollide() const;
    OnlineScreens(const std::vector<std::string>& strings, const std::vector<std::string>& jetText, LanScreens& lan);
    ~OnlineScreens();

    // The account kept in the profile in use (settings.dat's fields).
    struct AccountStore {
        std::function<assets::OnlineAccount()> load;
        std::function<bool(const assets::OnlineAccount&)> save;
        // The arcade pages' choices.
        std::function<assets::OnlineArcadeChoices()> loadArcade;
        std::function<bool(const assets::OnlineArcadeChoices&)> saveArcade;
        // The online career pages' choices.
        std::function<assets::OnlineCareerChoices()> loadCareer;
        std::function<bool(const assets::OnlineCareerChoices&)> saveCareer;
    };
    void setAccountStore(AccountStore store) {
        // (The port always autosaves: a pink slip needs no check of it.)
        careerPages_.setStore({store.loadCareer, store.saveCareer, nullptr});
        store_ = std::move(store);
    }
    // The servers' domain (the options' online.domain), and where a change
    // of it is kept.
    void setDomain(std::string domain, std::function<void(const std::string&)> saved) {
        domain_ = std::move(domain);
        saveDomain_ = std::move(saved);
    }
    const std::string& domain() const { return domain_; }
    // (Testing, dev builds) every server's name taken to be this address.
    void setEveryServerAt(uint32_t ip) { everyServerAt_ = ip; }

    bool loggedIn() const { return account_ != nullptr; }
    // The online career's source: the profile's career (null: none).
    void setCareer(std::function<game::career::Career*()> career) { careerSource_ = std::move(career); }
    // The game hosted or joined is a career game; its settings.
    bool careerGame() const { return careerGame_; }
    const game::career::OnlineCareerGame& careerSettings() const { return careerSettings_; }
    // A race's best lap or Show Off score, for the online stats (logged in
    // only): the route's world, the car, its bhp, the lap (s) and top speed
    // (mph), or the score.
    void reportLap(const std::string& world, const std::string& car, int bhp, float bestLap, float topSpeed);
    void reportShowOff(const std::string& world, const std::string& car, int score);
    net::online::OnlineStats* stats() { return stats_.get(); }
    // The session's events of this frame (online): its races' start and end
    // for the stats; `raceType` the session race's (RaceSpec::type).
    void sessionEvents(const std::vector<net::lan::SessionEvent>& events, const std::string& raceType);
    // Signed out: the account's connection closed, the game left.
    void signOut();

    // What a step asks of the front end (as LanScreens::Ask): a route of the
    // window, a message to show (its line in messageLine()), the box up
    // closed, a window to go to, the keyboard for editing().
    struct Ask {
        std::string route, message;
        bool closeMessage = false;
        std::string window;
        bool keyboard = false;
    };
    // Each frame, whatever window is up: the login, the matchmaking, the
    // account's connection.
    Ask update(float seconds);
    int messageLine() const { return messageLine_; }

    // --- LOGON ---
    void openLogon(play::FrontEndWindow& w);
    Ask stepLogon(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);

    // --- the account forms ---
    void openForm(play::FrontEndWindow& w, bool create);
    Ask stepForm(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    // The "replace the stored account?" question answered.
    Ask replaceAnswered(bool yes);

    // The keyboard's field: its title line, its text, its most characters;
    // edited() puts the keyboard's text back (and moves the form's focus on).
    struct Field {
        enum class Kind { Nick, Email, Password, Domain };
        Kind kind = Kind::Nick;
        size_t title = 0;
        std::string text;
        size_t most = 30;
    };
    const Field& editing() const { return editing_; }
    void edited(const std::string& text);
    // The window the keyboard goes back to.
    const std::string& keyboardReturn() const { return keyboardReturn_; }

    // --- ONLINE and MODE SELECT ---
    void openMain(play::FrontEndWindow& w);
    Ask stepMain(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    Ask stepMode(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);

    // --- the arcade game's CREATE ---
    void openArcadeCreate(play::FrontEndWindow& w);
    Ask stepArcadeCreate(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds,
                         const std::string& profileName);

    // --- SEARCH (its criteria), and QUICK JOIN ---
    void openSearch(play::FrontEndWindow& w);
    Ask stepSearch(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds,
                   const std::string& profileName);
    // --- SEARCH RESULTS ---
    void openResults(play::FrontEndWindow& w);
    Ask stepResults(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds, float seconds);

    // --- SCOREBOARD ---
    void openScoreboard(play::FrontEndWindow& w);
    Ask stepScoreboard(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds, float seconds);

    // --- the online career's CREATE and SEARCH ---
    void openCareerCreate(play::FrontEndWindow& w) { careerPages_.openCreate(w); }
    Ask stepCareerCreate(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds,
                         const std::string& profileName);
    void openCareerSearch(play::FrontEndWindow& w) { careerPages_.openSearch(w); }
    Ask stepCareerSearch(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds,
                         const std::string& profileName);

    // --- FRIENDS and PLAYERS (and their options) ---
    void openSocial(play::FrontEndWindow& w, const std::string& name);
    Ask stepSocial(play::FrontEndWindow& w, const std::string& name, frontend::UiCode code, frontend::UiSounds& sounds,
                   float seconds);
    // Their YES / NO box: its text, and the answer.
    const std::string& question() const { return question_; }
    // Opened over a session window (its SELECT4 / SELECT5): BACK goes back
    // to it, else to ONLINE.
    void socialFrom(const std::string& window) { socialReturn_ = window; }
    bool overSession() const { return !socialReturn_.empty(); }
    const std::string& socialReturn() const { return socialReturn_; }
    Ask questionAnswered(bool yes);

    // "No game sessions found. Do you want to create one?" answered.
    Ask noneFoundAnswered(bool yes);

    // The online_bg backdrop's window on top.
    const std::string& backdropChild() const { return backdropChild_; }

private:
    std::string line(size_t n) const;
    std::string jetLine(size_t n) const;
    void showForm(play::FrontEndWindow& w) const;
    void startLogin();
    void showArcade(play::FrontEndWindow& w) const;
    void showGroupCars(play::FrontEndWindow& w, frontend::UiSounds& sounds);
    int raceCollision_ = 1;  // the online game's COLLISION (hosted or joined)
    static void showCarPanel(play::FrontEndWindow& w, bool show);
    net::online::HostedGame hostedGame() const;
    void keepListing();
    void showSearch(play::FrontEndWindow& w) const;
    Ask stepQuick(float seconds);
    Ask joinFound(const net::online::FoundGame& game);
    // A career game's checks (the career, its cars), then joinFound.
    Ask joinChecked(const net::online::FoundGame& game);
    // The arcade choices from the profile, and back to it.
    void loadArcadeChoices();
    void saveArcadeChoices() const;
    void fillResults(play::FrontEndWindow& w);
    void showDetails(play::FrontEndWindow& w) const;
    const net::online::FoundGame* selectedGame(play::FrontEndWindow& w) const;

    const std::vector<std::string>& strings_;
    const std::vector<std::string>& jetText_;
    LanScreens& lan_;
    AccountStore store_;
    std::string domain_;
    std::function<void(const std::string&)> saveDomain_;
    uint32_t everyServerAt_ = 0;
    std::unique_ptr<net::online::Network> network_;
    std::mt19937 random_{std::random_device{}()};

    // The form: the edit buffers; create or connect; SUBMIT's state.
    bool create_ = false;
    assets::OnlineAccount edit_;
    std::string verify_;
    std::unique_ptr<frontend::ButtonFocus> focus_;
    std::string focusAfterKeyboard_;
    Field editing_;
    std::string keyboardReturn_;
    bool accountChanged_ = false;
    std::unique_ptr<net::online::Login> login_;
    std::unique_ptr<net::online::AccountConnection> account_;
    std::unique_ptr<net::online::OnlineStats> stats_;
    bool raceReported_ = false;  // this race's start was reported
    std::unique_ptr<ScoreboardScreen> scoreboard_;
    // The online career's pages, its source, the game's kind and settings.
    OnlineCareerScreens careerPages_;
    std::function<game::career::Career*()> careerSource_;
    bool careerGame_ = false;
    game::career::OnlineCareerGame careerSettings_;
    Ask careerAsk(const OnlineCareerScreens::Ask& a, const std::string& profileName);
    // The game hosted (as CREATE chose, arcade or career).
    Ask startHosting(const std::string& profileName);
    // This machine's players in a game: the player, then (a career team
    // race) the crew mates' places.
    std::vector<net::lan::LocalPlayer> localPlayers(const std::string& profileName, int team) const;
    int mostPlayers() const { return careerGame_ && careerSettings_.pinkSlip ? 2 : kMostInGame; }
    static constexpr int kMostInGame = 6;
    // The friends (with the login), the players met, the social windows.
    std::unique_ptr<net::online::FriendList> friends_;
    std::vector<SocialScreens::Player> met_;
    std::unique_ptr<SocialScreens> social_;
    std::string question_;
    std::string socialReturn_;
    Ask socialAsk(const SocialScreens::Ask& a, bool players);
    SocialScreens::Context socialContext();
    bool friendJoin_ = false;  // looking up a friend's game to join it
    Ask stepFriendJoin();
    // Our status (online, or playing in a game): what was last sent, and the
    // wait before a change goes (the original's 1 s).
    std::string statusSent_ = "-";
    float statusWait_ = 0;
    void keepStatus(float seconds);
    // The game we are in: hosted (its random session id) or joined.
    uint32_t hostedSession_ = 0;
    net::Address joinedGame_;
    uint32_t joinedSession_ = 0;
    std::string nick_;  // the account logged in with
    int messageLine_ = 0;

    // ONLINE's action: 0 QUICK JOIN, 1 SEARCH, 2 CREATE.
    int action_ = 0;
    std::string backdropChild_;

    // The arcade game's settings (as settings.dat keeps them: access, the
    // performance group, the mods allowed, collision).
    struct ArcadeSettings {
        int access = 0;     // 0 public, 1 private
        int group = 9999;   // 0..6 groups G..A, 7 all cars, 9999 any
        int mods = 1;       // 0 none, 1 standard, 2 prototype
        int collision = 1;  // 1 on
    } arcade_;
    std::unique_ptr<frontend::ButtonFocus> arcadeFocus_;
    bool carsShown_ = false;  // CARS IN GROUP shown
    std::unique_ptr<net::online::OnlinePlay> play_;
    bool creating_ = false;
    float creatingFor_ = 0;
    int listedPlayers_ = -1;
    bool listedPlaying_ = false;
    // The search's criteria, QUICK JOIN's wait, the join.
    net::online::ArcadeCriteria criteria_;
    std::unique_ptr<frontend::ButtonFocus> searchFocus_;
    bool quick_ = false, joining_ = false;
    float quickWaited_ = 0;
    std::string profileName_;
    std::vector<net::Address> shownGames_;  // the results' rows' games
    float resultsRefill_ = 0;
};

} // namespace engstrom
