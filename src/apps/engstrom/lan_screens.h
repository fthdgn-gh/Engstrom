#pragma once

// The LAN game's screens (docs/formats/front-end.md, "LAN"): the game list
// (`link_search`), the lobby (`link_lobby`) and the car choice
// (`link_selcar`); between the lobby and the car choice the custom race's
// group and setup screens, shared (CustomScreens::setShared): the host's
// choices go to every machine and a client's screens follow them. The
// session's stage says which screen every machine is on; the race the
// session launches is built here (its spec, its cars in grid order).

#include "custom_screens.h"
#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/race/race_car.h"
#include "game/race/race_spec.h"
#include "lan_game.h"
#include "play/front_end_window.h"
#include "play/turntable_view.h"

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace engstrom {

class LanScreens {
public:
    LanScreens(gfx::Device& device, const std::vector<std::string>& strings, const std::string& installDir,
               bool widescreen, CustomScreens& custom);
    ~LanScreens();

    // The custom race's screens (its car groups).
    const CustomScreens& custom() const { return custom_; }
    CustomScreens& custom() { return custom_; }

    // Two copies on one machine (--lan-ports): the ports the next opening takes.
    void setPorts(const LanGame::Ports& ports) { ports_ = ports; }

    // The network, made as the game list opens, gone as it is left.
    LanGame* game() { return game_.get(); }
    net::lan::LanSession* session() { return game_ ? &game_->session() : nullptr; }
    bool inSession() const { return game_ && game_->session().inSession(); }
    bool hosting() const { return game_ && game_->session().hosting(); }
    void close();
    // The network started (if it is not), for the LAN game or the online
    // one; false: it could not be.
    bool startNetwork();
    // The online game's session (the matchmaking brought the machines
    // together): leaving goes to ONLINE, not the game list, and nothing
    // searches the LAN. `closing`: called before the network closes.
    void setOnline(bool online, std::function<void()> closing = nullptr) {
        online_ = online;
        closing_ = std::move(closing);
    }
    bool online() const { return online_; }
    // A join the matchmaking started: its events end it as a LAN join's.
    void setJoining() { joining_ = true; }
    // The window a session left goes back to.
    std::string listWindow() const { return online_ ? "online_main" : "link_search"; }
    // The session was left for a network error (net::lan::LanSession::leftLost).
    bool leftLost() const;

    // What a step asks of the front end: a route of the window to follow, a
    // message of the flow file to show, the box up closed, a window to go to.
    struct Ask {
        std::string route, message;
        bool closeMessage = false;
        std::string window;
    };

    // The game list. Opening starts the network (false: it could not be
    // started) and the search.
    bool openSearch(play::FrontEndWindow& w);
    Ask stepSearch(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds,
                   const std::string& profileName, float seconds);

    void openLobby(play::FrontEndWindow& w);
    Ask stepLobby(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);

    // The group and setup screens, shared: what a client sees as they open;
    // each step, a client follows the host and the host's choices go out.
    void openGroups(play::FrontEndWindow& w);
    void stepGroups(play::FrontEndWindow& w);
    void openSetup(play::FrontEndWindow& w);
    void stepSetup(play::FrontEndWindow& w);
    void setupDone();  // the host's last page chosen: the car choice, on every machine

    void openCarChoice(play::FrontEndWindow& w);
    // The car choice's six turning cars, each frame drawn; let go as a race
    // loads; their lens (the widescreen option).
    void stepViews(play::FrontEndWindow& w, float seconds);
    void releaseViews();
    void setWidescreen(bool on);
    Ask stepCarChoice(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);

    // The window the session's stage puts this machine on ("" none: no
    // session).
    std::string stageWindow() const;
    // BACK in a session window: the question it asks (the host's in the
    // lobby, the host's past it, a client's; at the car choice the ready
    // goes too); its YES.
    std::string askLeave();
    Ask leave();
    // The session's events, each frame (the front end's or a race's): what
    // the front end is to show or do now.
    Ask events(const std::vector<net::lan::SessionEvent>& events);

    // The race the session launched: built as its loading screen asks.
    bool buildRace();
    const game::RaceSpec* race() const { return race_ ? &*race_ : nullptr; }
    const std::vector<game::RaceEntry>& entries() const { return entries_; }
    const std::vector<assets::CarLook>& looks() const { return looks_; }
    const std::vector<std::pair<uint32_t, uint32_t>>& cars() const { return cars_; }

private:
    bool online_ = false;
    std::function<void()> closing_;
    std::string line(size_t n) const;
    void fillGames(play::FrontEndWindow& w);
    void fillSlots(play::FrontEndWindow& w);
    void showCars(play::FrontEndWindow& w);

    const game::PartsData& parts();

    gfx::Device& device_;
    const std::vector<std::string>& strings_;
    std::string installDir_;
    CustomScreens& custom_;
    LanGame::Ports ports_;
    std::unique_ptr<LanGame> game_;
    std::vector<net::Address> shown_;  // the game list's games, by row (after NEW GAME)
    std::unique_ptr<game::PartsData> parts_;
    bool widescreen_ = true;
    struct CarView {
        std::unique_ptr<play::TurntableView> turntable;
        std::string shown;  // the car block shown (its key)
    };
    std::array<CarView, 6> views_;
    float refresh_ = 0;     // the game list's: rebuilt each second
    bool joining_ = false;  // JOINING GAME... up
    // The host's set-up as last sent (-1, "": not yet).
    int sentGroup_ = -1, sentStage_ = -1, sentLaps_ = -1, sentTime_ = -1, sentWeather_ = -1;
    std::string sentDistrict_, sentRoute_;
    std::optional<game::RaceSpec> race_;
    std::vector<game::RaceEntry> entries_;
    std::vector<assets::CarLook> looks_;
    std::vector<std::pair<uint32_t, uint32_t>> cars_;
};

} // namespace engstrom
