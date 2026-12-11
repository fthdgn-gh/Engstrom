#pragma once

// Playing online once logged in (docs/formats/online.md): the servers'
// names looked up, then the matchmaking on the LAN game's transport, which
// hosts a game on the master's list or joins one.

#include "net/lan/lan_transport.h"
#include "net/online/game_search.h"
#include "net/online/gamespy.h"
#include "net/online/matchmaking.h"
#include "net/online/online_network.h"
#include "net/online/server_list.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>

namespace net::online {

class OnlinePlay {
public:
    struct Hooks {
        std::function<uint32_t()> random;
        // This machine's address toward another (net::localAddressToward).
        std::function<uint32_t(uint32_t ip)> localAddressToward;
    };

    OnlinePlay(Network& network, const Game& game, const Servers& servers, lan::LanTransport& transport, Hooks hooks);
    ~OnlinePlay();

    void update(float seconds);
    // The names looked up; failed: one is unknown (nothing can be done).
    bool ready() const { return matchmaking_ != nullptr; }
    bool failed() const { return failed_; }

    // --- the host (once ready) ---
    void host(const HostedGame& game);
    void changeHosted(const HostedGame& game);
    void stopHosting();
    bool listed() const { return matchmaking_ && matchmaking_->listed(); }

    // --- a joiner (once ready) ---
    // The search (the list server's).
    GameSearch* search() { return search_.get(); }
    // Joining a game found (with our `players`).
    void join(const FoundGame& game, int players);
    void join(const ListedGame& game, int players, uint32_t ourPublicIp);

    Matchmaking* matchmaking() { return matchmaking_.get(); }

private:
    Network& network_;
    Game game_;
    Servers servers_;
    lan::LanTransport& transport_;
    Hooks hooks_;
    bool failed_ = false;
    std::unique_ptr<NameLookup> master_, natneg1_, natneg2_, list_;
    std::unique_ptr<ServerList> serverList_;
    std::unique_ptr<GameSearch> search_;
    std::unique_ptr<Matchmaking> matchmaking_;
};

} // namespace net::online
