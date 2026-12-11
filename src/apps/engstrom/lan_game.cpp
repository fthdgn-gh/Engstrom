#include "lan_game.h"

#include "core/log.h"

namespace engstrom {

std::unique_ptr<LanGame> LanGame::open(const Ports& ports, std::string* error) {
    std::unique_ptr<LanGame> g(new LanGame());
    g->search_ = net::UdpSocket::open(ports.search, true, error);
    if (!g->search_) return nullptr;
    g->game_ = net::UdpSocket::open(ports.game, false, error);
    if (!g->game_) return nullptr;

    LanGame* self = g.get();
    net::lan::LanTransport::Hooks hooks;
    hooks.localAddressToward = [](uint32_t ip) { return net::localAddressToward(ip); };
    hooks.random = [self] { return uint32_t(self->random_()); };
    hooks.gamePort = ports.game;
    hooks.searchTo = ports.searchTo;
    g->transport_ = std::make_unique<net::lan::LanTransport>(*g->search_, *g->game_, hooks);
    g->session_ = std::make_unique<net::lan::LanSession>(
        *g->transport_, net::lan::LanSession::Hooks{[self] { return uint32_t(self->random_()); }});
    core::logInfo("lan: network up (search " + std::to_string(ports.search) + ", game " + std::to_string(ports.game) +
                  ")");
    return g;
}

} // namespace engstrom
