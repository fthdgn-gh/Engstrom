#pragma once

// A LAN race on this machine (docs/formats/network.md): the race's cars tied
// to the session's players. This machine's cars are told to the session each
// frame and their finishes reported; the other machines' cars are driven by
// their car states (net::lan::RemoteCar); the start waits for the session's
// clock; the session's notices go to the HUD.

#include "game/race/race_session.h"
#include "net/lan/lan_session.h"

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace play {

class LanRace {
public:
    using Key = std::pair<uint32_t, uint32_t>;  // (machine, index) as the session knows the player

    // `cars`: each race car's player, in the race's car order.
    LanRace(net::lan::LanSession& session, std::vector<Key> cars, game::RaceSession& race);
    ~LanRace();

    // Before the race's steps: loaded (the first frame), the countdown held
    // to the session's start clock, the go at its race stage.
    void beforeSteps(game::RaceSession& race);
    // After them: this machine's cars' states, their finishes.
    void afterSteps(game::RaceSession& race, bool paused);
    // The session's events of this frame: notices for the HUD (texts from the
    // game's string table `strings`).
    std::vector<std::string> notices(const std::vector<net::lan::SessionEvent>& events,
                                     const std::vector<std::string>& strings) const;
    // The session has left the race (back to the lobby, or ended).
    bool over() const;
    bool hosting() const { return session_.hosting(); }
    // A watcher's next car after race car `current` (docs/formats/front-end.md,
    // "LAN"): the session's next player round its table that races and is
    // not gone, as a race car index; -1 when none (or `current` is not a
    // player's car).
    int nextToWatch(int current) const;
    // Race car `car`'s player has left.
    bool gone(int car) const;
    // Race car `car`'s label (docs/formats/front-end.md, "LAN"): the other
    // machines' cars not gone, and this machine's once finished; the
    // player's name cut to 15 characters, " (PAUSED)" (`strings` line 53)
    // while its machine is paused. Empty: none.
    std::string label(const game::RaceSession& race, int car, const std::vector<std::string>& strings) const;
    // Stages 10 and 11: "Waiting for players..." shows.
    bool waiting() const;
    // This machine's way out (the pause's ABANDON, the results' row): the
    // host takes everyone back to the lobby, a client leaves the session;
    // with `leaveSession` (a pink slip forfeited) the host leaves it too.
    void quit(bool leaveSession = false);
    // The network lost (sending failing for 3 s), seen two frames running.
    bool networkLost();
    // Its box answered: this machine leaves, network lost (host or not).
    void leaveLost() { session_.leaveLost(); }

    // The start's hold before the session's start clock: the grid sweep's
    // view, no count shown (the count shows from 3 s).
    static constexpr float kHeld = 3.005f;

private:
    class Driver;
    net::lan::LanSession& session_;
    std::vector<Key> cars_;
    std::vector<std::unique_ptr<Driver>> drivers_;
    std::vector<bool> reported_;  // finishes told
    std::vector<int> recovers_;   // put-backs told
    bool begun_ = false;
    int lostFrames_ = 0;
};

} // namespace play
