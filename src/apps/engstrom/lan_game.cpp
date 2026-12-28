#include "lan_game.h"

#include "core/log.h"
#include "net/network.h"

namespace engstrom {

namespace {

// (Testing) a port whose sends fail from a time on: the race's network error.
class FailingSends : public net::Datagrams {
public:
    FailingSends(net::Datagrams& inner, const float& clock, float after)
        : inner_(inner), clock_(clock), after_(after) {}
    bool send(const net::Address& to, const uint8_t* data, size_t size) override {
        return clock_ < after_ && inner_.send(to, data, size);
    }
    bool receive(net::Address& from, std::vector<uint8_t>& data) override { return inner_.receive(from, data); }

private:
    net::Datagrams& inner_;
    const float& clock_;
    float after_;
};

} // namespace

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
    hooks.gamePort = g->game_->port();  // (the one it got, when any would do)
    hooks.searchTo = ports.searchTo;
    hooks.stayAwakeBy = {net::stayAwakeAddress(), 9};  // (9: the discard port)
    net::Datagrams* game = g->game_.get();
    if (ports.failSendsAfter >= 0) {
        g->failing_ = std::make_unique<FailingSends>(*g->game_, g->clock_, ports.failSendsAfter);
        game = g->failing_.get();
    }
    g->transport_ = std::make_unique<net::lan::LanTransport>(*g->search_, *game, hooks);
    g->session_ = std::make_unique<net::lan::LanSession>(
        *g->transport_, net::lan::LanSession::Hooks{[self] { return uint32_t(self->random_()); }});
    core::logInfo("lan: network up (search " + std::to_string(g->search_->port()) + ", game " +
                  std::to_string(g->game_->port()) + ")");
    return g;
}

} // namespace engstrom
