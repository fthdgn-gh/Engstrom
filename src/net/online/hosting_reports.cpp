#include "net/online/hosting_reports.h"

#include "core/byte_reader.h"

// docs/formats/online.md, "Hosting reports".

#include "core/log.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace net::online {

namespace {

constexpr uint8_t kQuery = 0, kChallenge = 1, kEcho = 2, kHeartbeat = 3, kAddError = 4, kEchoReply = 5;
constexpr uint8_t kClientMessage = 6, kClientMessageAck = 7, kKeepAlive = 8;
constexpr uint8_t kNatMagic[6] = {0xfd, 0xfc, 0x1e, 0x66, 0x6a, 0xb2};

void put(std::vector<uint8_t>& out, const std::string& text) {
    out.insert(out.end(), text.begin(), text.end());
    out.push_back(0);
}

void putKey(std::vector<uint8_t>& out, uint32_t key) {
    for (int i = 0; i < 4; ++i) out.push_back(uint8_t(key >> (8 * i)));
}

std::string dotted(uint32_t ip) {
    return std::to_string(ip >> 24) + "." + std::to_string((ip >> 16) & 0xff) + "." + std::to_string((ip >> 8) & 0xff) +
           "." + std::to_string(ip & 0xff);
}

// The standard keys' names (GameSpy's numbering); the game's own are "key<n>".
std::string keyName(int key) {
    switch (key) {
        case 1:
            return "hostname";
        case 2:
            return "gamename";
        case 6:
            return "gametype";
        case 8:
            return "numplayers";
        case 10:
            return "maxplayers";
        case 11:
            return "gamemode";
        default:
            return "key" + std::to_string(key);
    }
}

} // namespace

HostingReports::HostingReports(const Game& game, const Address& master, Hooks hooks)
    : gameNames_(game), master_(master), hooks_(std::move(hooks)) {}

void HostingReports::start(const HostedGame& game) {
    if (running_) stop();
    game_ = game;
    running_ = true;
    instanceKey_ = 0;
    for (int i = 0; i < 4; ++i) {
        const uint32_t r = hooks_.random ? hooks_.random() : uint32_t(i);
        instanceKey_ |= (r % 0xff) << (8 * i);
    }
    waiting_ = 1;
    changed_ = false;
    sentOne_ = false;
    sinceHeartbeat_ = sinceKeepAlive_ = 0;
    publicStored_ = 0;
    publicPort_ = 0;
    recentMessages_.clear();
}

void HostingReports::change(const HostedGame& game) {
    game_ = game;
    if (!running_) return;
    if (sentOne_ && sinceHeartbeat_ < kChangeAtMost)
        changed_ = true;  // reported by update()
    else
        sendHeartbeat(1);
}

void HostingReports::stop() {
    if (!running_) return;
    sendHeartbeat(2);
    running_ = false;
}

std::vector<int> HostingReports::keys() const {
    std::vector<int> k = {1, 2, 8, 10, 6, 11, 50, 51, 52, 53};
    for (const auto& a : game_.attributes) {
        if (54 + a.id > 0 && 54 + a.id < 0xff) k.push_back(54 + a.id);
    }
    return k;
}

std::string HostingReports::keyValue(int key) const {
    switch (key) {
        case 1:
        case 2:  // the original's: gamename carries the session's name too
            return game_.name;
        case 6:
            return game_.career ? "Career" : "Arcade";
        case 8:
        case 50:
            return std::to_string(game_.players);
        case 10:
            return std::to_string(game_.players + game_.openSlots);
        case 11:
            return std::string(game_.isPrivate ? "closed" : "open") + (game_.playing ? "playing" : "waiting");
        case 51:
            return std::to_string(game_.openSlots);
        case 52:
            return game_.isPrivate ? "1" : "0";
        case 53:
            return std::to_string(int32_t(game_.sessionId));
        default:
            for (const auto& a : game_.attributes) {
                if (54 + a.id == key) return a.isText ? a.text : std::to_string(a.number);
            }
            return {};
    }
}

std::vector<uint8_t> HostingReports::heartbeat(int state) const {
    std::vector<uint8_t> out = {kHeartbeat};
    putKey(out, instanceKey_);
    const size_t most = std::min<size_t>(hooks_.localAddresses.size(), 5);
    for (size_t i = 0; i < most; ++i) {
        put(out, "localip" + std::to_string(i));
        put(out, dotted(hooks_.localAddresses[i]));
    }
    put(out, "localport");
    put(out, std::to_string(hooks_.localPort));
    put(out, "natneg");
    put(out, "1");
    if (state != 0) {
        put(out, "statechanged");
        put(out, std::to_string(state));
    }
    put(out, "gamename");
    put(out, gameNames_.name);
    // The address as the challenge gave it: the original keeps the number as
    // read and writes it as it is.
    put(out, "publicip");
    put(out, std::to_string(int32_t(publicStored_)));
    put(out, "publicport");
    put(out, std::to_string(publicPort_));
    if (state == 2) {
        out.push_back(0);
        return out;
    }
    for (const int key : keys()) {
        put(out, keyName(key));
        put(out, keyValue(key));
    }
    out.push_back(0);
    // No player and no team keys: a count of 0 (two bytes) and an empty list.
    for (int section = 0; section < 2; ++section) out.insert(out.end(), {0, 0, 0});
    return out;
}

void HostingReports::queryReply(const uint8_t* body, size_t size, std::vector<uint8_t>& out) const {
    // Three lists (server, player, team keys): a count (0 none, 0xff all)
    // and that many key ids. A list that does not fit: the header alone.
    std::vector<int> lists[3];
    int counts[3] = {};
    size_t at = 0;
    for (int l = 0; l < 3; ++l) {
        if (at >= size) return;
        counts[l] = body[at++];
        if (counts[l] == 0xff) continue;
        if (at + size_t(counts[l]) > size) return;
        for (int i = 0; i < counts[l]; ++i) lists[l].push_back(body[at++]);
    }
    if (counts[0] == 0xff) {
        for (const int key : keys()) {
            put(out, keyName(key));
            put(out, keyValue(key));
        }
        out.push_back(0);
    } else {
        for (const int key : lists[0]) put(out, keyValue(key));  // values only, in the order asked
    }
    // No players or teams: a count of 0, and for "all" an empty list of key names.
    for (int l = 1; l < 3; ++l) {
        if (counts[l] == 0) continue;
        out.insert(out.end(), {0, 0});
        if (counts[l] == 0xff) out.push_back(0);
    }
    if (out.size() > kMostReply) {
        out.resize(kMostReply);
        out.back() = 0;
    }
}

void HostingReports::sendHeartbeat(int state) {
    if (hooks_.send) hooks_.send(master_, heartbeat(state));
    sinceHeartbeat_ = sinceKeepAlive_ = 0;
    sentOne_ = true;
    if (state != 0) changed_ = false;
}

void HostingReports::update(float seconds) {
    if (!running_) return;
    sinceHeartbeat_ += seconds;
    sinceKeepAlive_ += seconds;
    if (waiting_ >= 1) {
        if (!sentOne_ || sinceHeartbeat_ > kChallengeWait) {
            if (waiting_ > kChallengeTries) {
                waiting_ = 0;
                core::logWarning("online: no challenge value was received from the master server");
            } else {
                sendHeartbeat(3);
                ++waiting_;
            }
        }
    } else if (changed_ && sinceHeartbeat_ > kChangeAtMost) {
        sendHeartbeat(1);
    } else if (!sentOne_ || sinceHeartbeat_ > kHeartbeatEvery) {
        sendHeartbeat(0);
    }
    if (sinceKeepAlive_ > kKeepAliveEvery) {
        std::vector<uint8_t> k = {kKeepAlive};
        putKey(k, instanceKey_);
        if (hooks_.send) hooks_.send(master_, k);
        sinceKeepAlive_ = 0;
    }
}

bool HostingReports::receive(const Address& from, const uint8_t* data, size_t size) {
    if (size < 2 || data[0] != 0xfe || data[1] != 0xfd) return false;
    if (!running_ || size < 7) return true;
    if (waiting_ > 0) waiting_ = 0;  // any query ends the wait for the challenge
    const uint8_t type = data[2];
    const uint32_t key = uint32_t(data[3]) | uint32_t(data[4]) << 8 | uint32_t(data[5]) << 16 | uint32_t(data[6]) << 24;
    std::vector<uint8_t> reply = {type, data[3], data[4], data[5], data[6]};
    const uint8_t* body = data + 7;
    const size_t bodySize = size - 7;
    switch (type) {
        case kChallenge: {
            // The challenge: 1..65 bytes with its NUL.
            const uint8_t* end = std::find(body, body + bodySize, uint8_t(0));
            if (end == body + bodySize || end == body || end - body > 64) return true;
            const std::string challenge(body, end);
            // Our public address may ride at its end, as "%08X%04X".
            if (challenge.size() >= 12) {
                unsigned ip = 0, port = 0;
                if (std::sscanf(challenge.c_str() + challenge.size() - 12, "%8X%4X", &ip, &port) == 2 && ip && port &&
                    (ip != publicStored_ || port != publicPort_)) {
                    publicStored_ = ip;
                    publicPort_ = uint16_t(port);
                    // The original puts the number into an address as it is in
                    // memory (little-endian): the address's bytes run backwards.
                    const uint32_t address = (ip >> 24) | ((ip >> 8) & 0xff00) | ((ip << 8) & 0xff0000) | (ip << 24);
                    if (hooks_.publicAddress) hooks_.publicAddress(address, publicPort_);
                }
            }
            put(reply, challengeAnswer(gameNames_.secretKey, challenge));
            break;
        }
        case kEcho:
            reply[0] = kEchoReply;
            reply.insert(reply.end(), body, body + std::min<size_t>(bodySize, 32));
            break;
        case kAddError:
            if (key == instanceKey_ && waiting_ != -1) {
                waiting_ = -1;
                core::logWarning(
                    "online: the master server refused the game (" +
                    (bodySize > 1 ? core::fixedText(reinterpret_cast<const char*>(body + 1), bodySize - 1)
                                  : std::string()) +
                    ")");
            }
            return true;
        case kClientMessage: {
            if (key != instanceKey_ || bodySize < 4) return true;
            reply[0] = kClientMessageAck;
            reply.insert(reply.end(), body, body + 4);
            const uint32_t messageKey =
                uint32_t(body[0]) | uint32_t(body[1]) << 8 | uint32_t(body[2]) << 16 | uint32_t(body[3]) << 24;
            const bool seen =
                std::find(recentMessages_.begin(), recentMessages_.end(), messageKey) != recentMessages_.end();
            if (!seen) {
                recentMessages_.push_back(messageKey);
                if (recentMessages_.size() > 10) recentMessages_.erase(recentMessages_.begin());
                const uint8_t* message = body + 4;
                const size_t messageSize = bodySize - 4;
                if (messageSize >= 10 && std::equal(kNatMagic, kNatMagic + 6, message) && hooks_.natCookie) {
                    hooks_.natCookie(uint32_t(message[6]) << 24 | uint32_t(message[7]) << 16 |
                                     uint32_t(message[8]) << 8 | message[9]);
                }
            }
            break;
        }
        case kQuery:
            queryReply(body, bodySize, reply);
            break;
        default:
            return true;
    }
    if (hooks_.send) hooks_.send(from, reply);
    return true;
}

} // namespace net::online
