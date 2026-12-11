#include "net/online/online_play.h"

#include "core/log.h"

namespace net::online {

OnlinePlay::OnlinePlay(Network& network, const Game& game, const Servers& servers, lan::LanTransport& transport,
                       Hooks hooks)
    : network_(network), game_(game), servers_(servers), transport_(transport), hooks_(std::move(hooks)) {
    master_ = network_.lookUp(servers_.master);
    natneg1_ = network_.lookUp(servers_.natneg1);
    natneg2_ = network_.lookUp(servers_.natneg2);
    list_ = network_.lookUp(servers_.list);
}

OnlinePlay::~OnlinePlay() {
    if (matchmaking_) matchmaking_->stopHosting();
}

void OnlinePlay::update(float seconds) {
    if (!matchmaking_ && !failed_) {
        if (!master_->done() || !natneg1_->done() || !natneg2_->done() || !list_->done()) return;
        if (!master_->ip() || !natneg1_->ip() || !natneg2_->ip() || !list_->ip()) {
            core::logWarning("online: the matchmaking servers' names are not known");
            failed_ = true;
            return;
        }
        Matchmaking::Hooks h;
        h.game = game_;
        h.natneg[0] = {natneg1_->ip(), Servers::kNatnegPort};
        h.natneg[1] = {natneg2_->ip(), Servers::kNatnegPort};
        h.openSocket = [this] { return network_.openDatagrams(); };
        h.random = hooks_.random;
        h.privateIp = hooks_.localAddressToward ? hooks_.localAddressToward(master_->ip()) : 0;
        const Address listAt{list_->ip(), Servers::kListPort};
        serverList_ =
            std::make_unique<ServerList>(game_, [this, listAt] { return network_.connect(listAt); }, hooks_.random);
        search_ = std::make_unique<GameSearch>(*serverList_);
        // The negotiation's cookie goes to the host through the list server.
        h.sendCookie = [this](const Address& host, uint32_t cookie) {
            serverList_->sendTo(host, {0xfd, 0xfc, 0x1e, 0x66, 0x6a, 0xb2, uint8_t(cookie >> 24), uint8_t(cookie >> 16),
                                       uint8_t(cookie >> 8), uint8_t(cookie)});
        };
        matchmaking_ = std::make_unique<Matchmaking>(transport_, std::move(h));
    }
    if (search_) search_->update(seconds);
    if (matchmaking_) matchmaking_->update(seconds);
}

void OnlinePlay::host(const HostedGame& game) {
    if (matchmaking_) matchmaking_->host(game, {master_->ip(), Servers::kMasterPort});
}

void OnlinePlay::changeHosted(const HostedGame& game) {
    if (matchmaking_) matchmaking_->changeHosted(game);
}

void OnlinePlay::stopHosting() {
    if (matchmaking_) matchmaking_->stopHosting();
}

void OnlinePlay::join(const FoundGame& found, int players) {
    ListedGame g;
    g.publicAddress = found.server.publicAddress;
    g.privateIp = found.server.privateIp;
    g.privatePort = found.server.privatePort;
    g.flags = found.server.flags;
    g.sessionId = found.sessionId;
    join(g, players, serverList_ ? serverList_->ourPublicIp() : 0);
}

void OnlinePlay::join(const ListedGame& game, int players, uint32_t ourPublicIp) {
    if (matchmaking_) matchmaking_->join(game, players, ourPublicIp);
}

} // namespace net::online
