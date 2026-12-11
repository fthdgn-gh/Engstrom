#include "net/online/matchmaking.h"

// docs/formats/online.md, "Joining".

#include "core/log.h"
#include "net/lan/lan_packets.h"

#include <algorithm>

namespace net::online {

namespace {

constexpr uint8_t kPrefix[3] = {0xd2, 0xc8, 0x2a};

std::vector<uint8_t> message(Matchmaking::Kind kind, size_t size) {
    std::vector<uint8_t> m(size, 0);
    std::copy(kPrefix, kPrefix + 3, m.begin());
    m[3] = kind;
    return m;
}

} // namespace

std::vector<uint8_t> Matchmaking::joinMessage(bool direct, const Address& publicAddress, const Address& privateAddress,
                                              int players) {
    auto m = message(kJoin, 0x2c);
    lan::putU32(m, 4, direct ? 1 : 0);
    lan::putAddress(m, 8, publicAddress);
    lan::putAddress(m, 0x18, privateAddress);
    lan::putU32(m, 0x28, uint32_t(players));
    return m;
}

std::vector<uint8_t> Matchmaking::peerMessage(const Address& address, uint32_t id, int players) {
    auto m = message(kPeer, 0x1c);
    if (address.ip || address.port) lan::putAddress(m, 4, address);  // the host's own: all zeros
    lan::putU32(m, 0x14, id);
    lan::putU32(m, 0x18, uint32_t(players));
    return m;
}

std::vector<uint8_t> Matchmaking::negotiateMessage(uint32_t cookie, uint32_t peer, int players, uint8_t index) {
    auto m = message(kNegotiate, 0x14);
    lan::putU32(m, 4, cookie);
    lan::putU32(m, 8, peer);
    lan::putU32(m, 0xc, uint32_t(players));
    m[0x10] = index;
    return m;
}

Matchmaking::Matchmaking(lan::LanTransport& transport, Hooks hooks) : transport_(transport), hooks_(std::move(hooks)) {
    transport_.setRawHandler(
        [this](const Address& from, const uint8_t* data, size_t size) { return receiveRaw(from, data, size); });
    transport_.setMatchHandler([this](const Address& from, const std::vector<uint8_t>& m) { receiveMatch(from, m); });
}

Matchmaking::~Matchmaking() {
    stopHosting();
    transport_.setRawHandler(nullptr);
    transport_.setMatchHandler(nullptr);
}

void Matchmaking::send(const Address& to, const std::vector<uint8_t>& m) {
    transport_.sendToAddress(to, m, true);
}

// --- The host ---------------------------------------------------------------

void Matchmaking::host(const HostedGame& game, const Address& master) {
    stopHosting();
    // (listed_ stays: the original's flag is never cleared, so only the
    // first game hosted waits for the master.)
    clients_.clear();
    HostingReports::Hooks h;
    h.send = [this](const Address& to, const std::vector<uint8_t>& d) { return transport_.sendDatagram(to, d); };
    h.localAddresses = {hooks_.privateIp};
    h.localPort = transport_.gamePort();
    h.random = hooks_.random;
    h.publicAddress = [this](uint32_t ip, uint16_t port) {
        ourPublicIp_ = ip;
        ourPublicPort_ = port;
        listed_ = true;
    };
    h.natCookie = [this](uint32_t cookie) {
        // A joiner wants a way in: we negotiate as index 0.
        if (pending_.size() < kMostPending) pending_.push_back({cookie, 0, 0, 0, true});
    };
    reports_ = std::make_unique<HostingReports>(hooks_.game, master, std::move(h));
    reports_->start(game);
}

void Matchmaking::changeHosted(const HostedGame& game) {
    if (reports_) reports_->change(game);
}

void Matchmaking::stopHosting() {
    if (reports_) reports_->stop();
    reports_.reset();
}

void Matchmaking::onJoin(const Address& from, const std::vector<uint8_t>& m) {
    if (!transport_.hosting() || m.size() < 0x2c) return;
    const bool direct = lan::getU32(&m[4]) != 0;
    Address reached = from;
    if (!direct) {
        // Only after a negotiation: the address it reached.
        if (!negotiated_) return;
        reached = *negotiated_;
        negotiated_.reset();
    }
    Client c;
    c.players = int(lan::getU32(&m[0x28]));
    c.reached = reached;
    c.publicAddress = lan::getAddress(&m[8]);
    c.privateAddress = lan::getAddress(&m[0x18]);
    c.id = transport_.addPeer(0, reached, c.players);
    if (c.id == lan::LanTransport::kEveryone) {
        send(reached, message(kRefused, 4));
        return;
    }
    // Clients that left are forgotten.
    const auto ids = transport_.machines();
    clients_.erase(std::remove_if(clients_.begin(), clients_.end(),
                                  [&](const Client& o) {
                                      return o.id == c.id || std::find(ids.begin(), ids.end(), o.id) == ids.end();
                                  }),
                   clients_.end());
    send(reached, peerMessage({}, lan::LanTransport::kHost, transport_.localPlayers()));
    for (const Client& older : clients_) {
        if (older.publicAddress.ip == c.publicAddress.ip) {
            // Behind the same router: each is told the other's private address.
            send(older.reached, peerMessage(c.privateAddress, c.id, c.players));
            send(reached, peerMessage(older.privateAddress, older.id, older.players));
        } else {
            const uint32_t cookie = hooks_.random ? hooks_.random() : 1;
            send(older.reached, negotiateMessage(cookie, c.id, c.players, 0));
            send(reached, negotiateMessage(cookie, older.id, older.players, 1));
        }
    }
    clients_.push_back(c);
}

// --- A joiner ---------------------------------------------------------------

void Matchmaking::join(const ListedGame& game, int players, uint32_t ourPublicIp) {
    transport_.startJoin(players);
    players_ = players;
    ourPublicIp_ = ourPublicIp;
    pending_.clear();
    negotiation_.reset();
    current_.reset();
    const uint16_t port = transport_.gamePort();
    const auto joinTo = [&](const Address& at, bool direct) {
        joinedAt_ = at;
        send(at, joinMessage(direct, {ourPublicIp_, port}, {hooks_.privateIp, port}, players_));
    };
    if ((game.flags & 2) && ourPublicIp != 0 && ourPublicIp == game.publicAddress.ip) {
        // The same router: the host's private address, at our own game port
        // (the original's choice; both use 8667).
        joinTo({game.privateIp, port}, true);
    } else if (game.flags & 1) {
        joinTo(game.publicAddress, true);
    } else {
        const uint32_t cookie = hooks_.random ? hooks_.random() : 1;
        joinedAt_ = game.publicAddress;
        if (hooks_.sendCookie) hooks_.sendCookie(game.publicAddress, cookie);
        startNegotiation({cookie, lan::LanTransport::kHost, players, 1, false});
    }
}

void Matchmaking::receiveMatch(const Address& from, const std::vector<uint8_t>& m) {
    if (m.size() < 4 || !std::equal(kPrefix, kPrefix + 3, m.begin())) return;
    switch (m[3]) {
        case kJoin:
            onJoin(from, m);
            return;
        case kRefused:
            transport_.joinRefused();
            return;
        case kNegotiate:
            if (m.size() >= 0x14 && pending_.size() < kMostPending)
                pending_.push_back({lan::getU32(&m[4]), lan::getU32(&m[8]), int(lan::getU32(&m[0xc])), m[0x10], false});
            return;
        case kPeer: {
            if (m.size() < 0x1c) return;
            const uint32_t id = lan::getU32(&m[0x14]);
            const int players = int(lan::getU32(&m[0x18]));
            // The host's own: the address our JOIN went to.
            transport_.addPeer(id, id == lan::LanTransport::kHost ? joinedAt_ : lan::getAddress(&m[4]), players);
            return;
        }
        default:
            return;
    }
}

// --- Negotiations -----------------------------------------------------------

void Matchmaking::startNegotiation(const Pending& p) {
    current_ = p;
    negotiationTime_ = 0;
    negotiationSocket_ = hooks_.openSocket ? hooks_.openSocket() : nullptr;
    NatNegotiation::Hooks h;
    h.sendFromGame = [this](const Address& to, const std::vector<uint8_t>& d) {
        return transport_.sendDatagram(to, d);
    };
    h.own = negotiationSocket_.get();
    h.localAddress = hooks_.privateIp;
    h.gamePort = transport_.gamePort();
    negotiation_ = std::make_unique<NatNegotiation>(hooks_.game, hooks_.natneg, p.cookie, p.index, std::move(h));
}

void Matchmaking::negotiationDone(const Address& reached) {
    const Pending p = *current_;
    if (p.peer == lan::LanTransport::kHost) {
        joinedAt_ = reached;
        send(reached, joinMessage(false, {ourPublicIp_, transport_.gamePort()},
                                  {hooks_.privateIp, transport_.gamePort()}, players_));
    } else {
        transport_.addPeer(p.peer, reached, p.players);  // another client: nothing is sent
    }
}

void Matchmaking::update(float seconds) {
    if (reports_) reports_->update(seconds);
    if (negotiation_) {
        negotiation_->update(seconds);
        negotiationTime_ += seconds;
        const auto r = negotiation_->result();
        bool over = negotiationTime_ > kNegotiationGivesUp;
        if (current_->host) {
            // The host's: done, it holds its place until the joiner's JOIN
            // (which takes the address reached) or the 20 s.
            if (r == NatNegotiation::Result::Done && !reachedHeld_) {
                negotiated_ = negotiation_->reached();
                reachedHeld_ = true;
            }
            over = over || r == NatNegotiation::Result::Failed || (reachedHeld_ && !negotiated_);
        } else {
            if (r == NatNegotiation::Result::Done) negotiationDone(negotiation_->reached());
            over = over || r != NatNegotiation::Result::Waiting;
        }
        if (over) {
            // A failure says nothing: the join's own give-up ends it.
            negotiation_.reset();
            negotiationSocket_.reset();
            current_.reset();
            negotiated_.reset();
            reachedHeld_ = false;
        }
    }
    if (!negotiation_ && !pending_.empty()) {
        const Pending p = pending_.front();
        pending_.pop_front();
        startNegotiation(p);
    }
}

bool Matchmaking::receiveRaw(const Address& from, const uint8_t* data, size_t size) {
    // (No scrambled LAN datagram starts FE FD or the negotiation's FD FC: they
    // would be types 0xf3 and 0xf0, which do not exist.)
    if (reports_ && size >= 2 && data[0] == 0xfe && data[1] == 0xfd) {
        reports_->receive(from, data, size);
        return true;
    }
    if (NatNegotiation::isNegotiation(data, size)) {
        if (negotiation_) negotiation_->receive(from, data, size);
        return true;
    }
    return false;
}

} // namespace net::online
