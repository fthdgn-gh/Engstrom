#include "net/lan/lan_transport.h"

// docs/formats/network.md: the transport, end to end.

#include "core/log.h"
#include "net/lan/scramble.h"

#include <algorithm>

namespace net::lan {

LanTransport::LanTransport(Datagrams& searchPort, Datagrams& gamePort, Hooks hooks)
    : searchPort_(searchPort), gamePort_(gamePort), hooks_(std::move(hooks)) {
    sequence_ = hooks_.random ? hooks_.random() : 0;
}

void LanTransport::host(std::u16string name, int players, int most) {
    leave();
    name_ = name.substr(0, 31);
    localPlayers_ = totalPlayers_ = players;
    most_ = most;
    mode_ = Mode::Hosting;
    core::logInfo("lan: hosting, " + std::to_string(players) + " of " + std::to_string(most) + " players");
}

void LanTransport::startSearch() {
    if (mode_ != Mode::Idle && mode_ != Mode::Searching) return;
    mode_ = Mode::Searching;
    for (size_t i = 0; i < nonce_.size(); i += 4) {
        const uint32_t r = hooks_.random ? hooks_.random() : uint32_t(i);
        for (size_t j = 0; j < 4; ++j) nonce_[i + j] = uint8_t(r >> (8 * j));
    }
    games_.clear();
    searchTimer_ = kSearchEvery;  // the first search goes on the next update
}

void LanTransport::stopSearch() {
    if (mode_ == Mode::Searching) mode_ = Mode::Idle;
}

void LanTransport::join(const FoundGame& game, int players) {
    const Address at = game.joinAt;  // `game` may be one of games_, which leave() clears
    leave();
    mode_ = Mode::Joining;
    localPlayers_ = players;
    hostAt_ = at;
    joinTimer_ = 0;
    core::logInfo("lan: joining " + toString(hostAt_));
    sendTo(hostAt_, numbered(type::kJoin, uint32_t(players)), true);
}

void LanTransport::startJoin(int players) {
    leave();
    mode_ = Mode::Joining;
    localPlayers_ = players;
    joinTimer_ = 0;
}

uint32_t LanTransport::addPeer(uint32_t id, const Address& address, int players) {
    if (mode_ == Mode::Hosting) {
        for (const Machine& m : machines_) {
            if (m.address == address) return m.id;  // already in
        }
        if (players < 1 || totalPlayers_ + players > most_) return kEveryone;
        id = sequence_++;
        while (id == kHost || id == kEveryone || id == kThisMachine) id = sequence_++;
        addMachine(id, address, players);
        return id;
    }
    if (mode_ != Mode::Joining && mode_ != Mode::Joined) return kEveryone;
    if (id == kHost) hostAt_ = address;
    onMachine({id, players, address});
    return id;
}

void LanTransport::joinRefused() {
    if (mode_ != Mode::Joining) return;
    core::logInfo("lan: the game is full");
    endGame(LanEvent::Kind::Refused, false);
}

bool LanTransport::sendDatagram(const Address& to, const std::vector<uint8_t>& data) {
    return gamePort_.send(to, data.data(), data.size());
}

void LanTransport::leave() {
    if (inGame()) {
        for (const Machine& m : machines_) sendRaw(m.address, {type::kLeave});
        core::logInfo("lan: left the game");
    }
    mode_ = Mode::Idle;
    machines_.clear();
    pending_.clear();
    totalPlayers_ = 0;
    games_.clear();
}

std::vector<uint32_t> LanTransport::machines() const {
    std::vector<uint32_t> ids;
    for (const Machine& m : machines_) ids.push_back(m.id);
    return ids;
}

bool LanTransport::send(uint32_t machine, const std::vector<uint8_t>& message, bool reliable) {
    if (machine == kEveryone) {
        bool all = true;
        for (const Machine& m : machines_) all = sendTo(m.address, message, reliable) && all;
        return all;
    }
    for (const Machine& m : machines_) {
        if (m.id == machine) return sendTo(m.address, message, reliable);
    }
    return false;
}

std::vector<LanEvent> LanTransport::takeEvents() {
    std::vector<LanEvent> out;
    out.swap(events_);
    return out;
}

// --- Sending ---------------------------------------------------------------

bool LanTransport::sendRaw(const Address& to, std::vector<uint8_t> plain) {
    scramble(plain.data(), plain.size());
    const bool sent = gamePort_.send(to, plain.data(), plain.size());
    if (sent) {
        sendFailing_ = -1;
    } else if (sendFailing_ < 0) {
        sendFailing_ = 0;
    }
    return sent;
}

bool LanTransport::sendTo(const Address& to, const std::vector<uint8_t>& message, bool reliable) {
    if (!reliable) return sendRaw(to, message);
    Pending p;
    p.sequence = sequence_++;
    p.to = to;
    p.wire = lan::reliable(p.sequence, message);
    scramble(p.wire.data(), p.wire.size());
    const bool sent = gamePort_.send(to, p.wire.data(), p.wire.size());
    if (sent) {
        sendFailing_ = -1;
    } else if (sendFailing_ < 0) {
        sendFailing_ = 0;
    }
    pending_.push_back(std::move(p));
    return sent;
}

// --- Time ------------------------------------------------------------------

void LanTransport::update(float seconds) {
    // A long frame (loading) counts as none for the silences and ages.
    const float silence = seconds > kLongFrame ? 0.0f : seconds;
    const auto resetOrAdd = [&](float& t) { t = seconds > kLongFrame ? 0.0f : t + silence; };

    if (mode_ == Mode::Searching) {
        searchTimer_ += seconds;
        if (searchTimer_ > kSearchEvery) {
            searchTimer_ = 0;
            const std::vector<uint8_t> s = search(nonce_);
            searchPort_.send({kBroadcastIp, hooks_.searchTo}, s.data(), s.size());
            if (hooks_.alsoSearchTo != 0) searchPort_.send({kBroadcastIp, hooks_.alsoSearchTo}, s.data(), s.size());
        }
        for (FoundGame& g : games_) resetOrAdd(g.age);
        games_.erase(
            std::remove_if(games_.begin(), games_.end(), [](const FoundGame& g) { return g.age > kGameDropped; }),
            games_.end());
    }
    if (mode_ == Mode::Hosting && hooks_.stayAwakeBy.ip != 0) {
        awakeTimer_ += seconds;
        if (awakeTimer_ > kStayAwakeEvery) {
            awakeTimer_ = 0;
            const uint8_t nothing = 0;
            searchPort_.send(hooks_.stayAwakeBy, &nothing, 1);
        }
    }
    if (mode_ == Mode::Joining) {
        joinTimer_ += seconds;
        if (joinTimer_ > kJoinGivesUp) {
            core::logInfo("lan: the host did not answer");
            endGame(LanEvent::Kind::JoinTimedOut, false);
        }
    }
    if (inGame()) {
        keepAliveTimer_ += seconds;
        if (keepAliveTimer_ > kKeepAliveEvery) {
            keepAliveTimer_ = 0;
            for (const Machine& m : machines_) sendRaw(m.address, {type::kKeepAlive});
        }
        for (size_t i = machines_.size(); i-- > 0;) {
            resetOrAdd(machines_[i].silence);
            if (machines_[i].silence > kMachineGone) dropMachine(i, true, true);
            if (!inGame()) break;  // the host went: the game is over
        }
    }

    for (size_t i = pending_.size(); i-- > 0;) {
        Pending& p = pending_[i];
        p.timer += seconds;
        if (p.timer <= kResendEvery) continue;
        p.timer = 0;
        if (++p.resends > kMostResends) {
            pending_.erase(pending_.begin() + long(i));
            continue;
        }
        gamePort_.send(p.to, p.wire.data(), p.wire.size());
    }
    for (Seen& s : seen_) s.age += seconds;
    seen_.erase(std::remove_if(seen_.begin(), seen_.end(), [](const Seen& s) { return s.age > kSeenKept; }),
                seen_.end());
    if (sendFailing_ >= 0) sendFailing_ += seconds;

    receiveSearchPort();
    receiveGamePort();
}

// --- Receiving -------------------------------------------------------------

void LanTransport::receiveSearchPort() {
    Address from;
    std::vector<uint8_t> data;
    while (searchPort_.receive(from, data)) {
        if (data.empty()) continue;
        if (data[0] == type::kSearch && mode_ == Mode::Hosting) {
            const auto nonce = readSearch(data);
            if (!nonce) continue;
            const uint32_t local = hooks_.localAddressToward ? hooks_.localAddressToward(from.ip) : 0;
            if (local == 0) continue;  // no route back: say nothing rather than a wrong address
            GameReply reply;
            reply.nonce = *nonce;
            reply.name = name_;
            reply.players = totalPlayers_;
            reply.most = most_;
            reply.host = {local, hooks_.gamePort};
            const std::vector<uint8_t> r = searchReply(reply);
            // Broadcast as the game does, and to the searcher too: a broadcast
            // leaves by one network adapter only, which may not be the
            // searcher's. The game takes either (it matches the nonce). (The
            // searcher's own port: on a LAN the game's, with --lan-ports a
            // third copy's.)
            searchPort_.send({kBroadcastIp, hooks_.searchTo}, r.data(), r.size());
            searchPort_.send(from, r.data(), r.size());
        } else if (data[0] == type::kSearchReply && mode_ == Mode::Searching) {
            const auto reply = readSearchReply(data);
            if (!reply || reply->nonce != nonce_) continue;
            // The reply's source rather than the address written in it: the
            // host's machine may have written another adapter's.
            const Address at{from.ip, reply->host.port};
            auto found = std::find_if(games_.begin(), games_.end(), [&](const FoundGame& g) { return g.joinAt == at; });
            if (found == games_.end()) found = games_.insert(games_.end(), FoundGame{});
            found->name = reply->name;
            found->players = reply->players;
            found->most = reply->most;
            found->joinAt = at;
            found->age = 0;
        }
    }
}

void LanTransport::receiveGamePort() {
    Address from;
    std::vector<uint8_t> data;
    while (gamePort_.receive(from, data)) {
        if (data.empty()) continue;
        if (rawHandler_ && rawHandler_(from, data.data(), data.size())) continue;
        scramble(data.data(), data.size());
        handle(from, data, 0);
    }
}

LanTransport::Machine* LanTransport::machineAt(const Address& address) {
    for (Machine& m : machines_) {
        if (m.address == address) return &m;
    }
    return nullptr;
}

void LanTransport::handle(const Address& from, const std::vector<uint8_t>& plain, size_t at) {
    const size_t size = plain.size() - at;
    const uint8_t t = plain[at];
    const auto number = [&] { return size >= 8 ? getU32(&plain[at + 4]) : 0u; };
    if (!isTransportType(t)) {
        Machine* m = machineAt(from);
        if (!m || !inGame()) return;  // not one of ours
        LanEvent e;
        e.kind = LanEvent::Kind::Message;
        e.machine = m->id;
        e.message.assign(plain.begin() + long(at), plain.end());
        events_.push_back(std::move(e));
        return;
    }
    switch (t) {
        case type::kReliable: {
            if (size < 11 || at != 0) return;
            const uint32_t sequence = number();
            sendRaw(from, numbered(type::kAck, sequence));  // every copy, before the check
            for (const Seen& s : seen_) {
                if (s.sequence == sequence && s.from == from) return;
            }
            seen_.push_back({sequence, from, 0});
            // The message without the wrapper's 3 trailing bytes.
            const std::vector<uint8_t> inner(plain.begin() + 8, plain.end() - 3);
            if (!inner.empty()) handle(from, inner, 0);
            return;
        }
        case type::kAck: {
            const uint32_t sequence = number();
            pending_.erase(std::remove_if(pending_.begin(), pending_.end(),
                                          [&](const Pending& p) { return p.sequence == sequence; }),
                           pending_.end());
            return;
        }
        case type::kPing:
            sendRaw(from, numbered(type::kPingAnswer, number()));
            return;
        case type::kKeepAlive:
            if (Machine* m = machineAt(from)) m->silence = 0;
            return;
        case type::kLeave:
            for (size_t i = 0; i < machines_.size(); ++i) {
                if (machines_[i].address == from) {
                    dropMachine(i, false, true);
                    break;
                }
            }
            return;
        case type::kRefused:
            if (mode_ == Mode::Joining) {
                core::logInfo("lan: the game is full");
                endGame(LanEvent::Kind::Refused, false);
            }
            return;
        case type::kJoin:
            if (mode_ == Mode::Hosting && size >= 8) onJoinRequest(from, int(number()));
            return;
        case type::kMachine:
            if (const auto note = readMachine(plain, at)) onMachine(*note);
            return;
        case type::kMatch:
            if (matchHandler_) matchHandler_(from, std::vector<uint8_t>(plain.begin() + long(at), plain.end()));
            return;
        default:
            return;  // 0xd3, 0xd6 (we send no pings), 0xdc..0xde
    }
}

void LanTransport::onJoinRequest(const Address& from, int players) {
    // A machine joining again from the same address replaces itself.
    for (size_t i = 0; i < machines_.size(); ++i) {
        if (machines_[i].address == from) {
            dropMachine(i, false, false);
            break;
        }
    }
    if (players < 1 || totalPlayers_ + players > most_) {
        sendTo(from, {type::kRefused}, true);
        return;
    }
    uint32_t id = sequence_++;
    while (id == kHost || id == kEveryone || id == kThisMachine) id = sequence_++;  // ids the session gives meanings
    const std::vector<Machine> older = machines_;
    const uint32_t local = hooks_.localAddressToward ? hooks_.localAddressToward(from.ip) : 0;
    // The original game sends to the address written here; Engstrom to the
    // one it joined.
    if (local == 0) core::logWarning("lan: no route back to " + toString(from) + ": the original game cannot join us");
    sendTo(from, machine({kHost, localPlayers_, {local, hooks_.gamePort}}), true);
    for (const Machine& m : older) {
        sendTo(m.address, machine({id, players, from}), true);
        sendTo(from, machine({m.id, m.players, m.address}), true);
    }
    addMachine(id, from, players);
}

void LanTransport::onMachine(const MachineNote& note) {
    if (mode_ != Mode::Joining && mode_ != Mode::Joined) return;
    if (note.id == kHost) {
        // The host's own note is the acceptance. Its datagrams come from the
        // address we joined, whatever it wrote.
        addMachine(kHost, hostAt_, note.players);
        if (mode_ == Mode::Joining) {
            mode_ = Mode::Joined;
            core::logInfo("lan: joined " + toString(hostAt_));
            LanEvent e;
            e.kind = LanEvent::Kind::Joined;
            events_.push_back(e);
        }
        return;
    }
    addMachine(note.id, note.address, note.players);
}

void LanTransport::addMachine(uint32_t id, const Address& address, int players) {
    for (size_t i = 0; i < machines_.size(); ++i) {
        if (machines_[i].address == address || machines_[i].id == id) {
            dropMachine(i, false, false);
            break;
        }
    }
    machines_.push_back({id, address, players, 0});
    if (mode_ == Mode::Hosting) totalPlayers_ += players;
    LanEvent e;
    e.kind = LanEvent::Kind::MachineJoined;
    e.machine = id;
    e.players = players;
    events_.push_back(e);
}

void LanTransport::dropMachine(size_t index, bool timedOut, bool tell) {
    const Machine m = machines_[index];
    machines_.erase(machines_.begin() + long(index));
    if (mode_ == Mode::Hosting) totalPlayers_ -= m.players;
    pending_.erase(
        std::remove_if(pending_.begin(), pending_.end(), [&](const Pending& p) { return p.to == m.address; }),
        pending_.end());
    if (!tell) return;
    if (m.id == kHost && mode_ != Mode::Hosting) {
        core::logInfo(timedOut ? "lan: the host timed out" : "lan: the host left");
        endGame(LanEvent::Kind::HostLeft, timedOut);
        return;
    }
    LanEvent e;
    e.kind = LanEvent::Kind::MachineLeft;
    e.machine = m.id;
    e.timedOut = timedOut;
    events_.push_back(e);
}

void LanTransport::endGame(LanEvent::Kind why, bool timedOut) {
    mode_ = Mode::Idle;
    machines_.clear();
    pending_.clear();
    totalPlayers_ = 0;
    LanEvent e;
    e.kind = why;
    e.timedOut = timedOut;
    events_.push_back(e);
}

} // namespace net::lan
