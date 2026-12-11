#include "net/online/nat_negotiation.h"

// docs/formats/online.md, "Getting through routers".

#include "core/log.h"

#include <algorithm>

namespace net::online {

namespace {

constexpr uint8_t kMagic[6] = {0xfd, 0xfc, 0x1e, 0x66, 0x6a, 0xb2};
constexpr uint8_t kVersion = 2;
constexpr uint8_t kInit = 0, kInitAck = 1, kErtTest = 2, kErtAck = 3, kConnect = 5, kConnectAck = 6, kPing = 7;
constexpr size_t kShortest = 0x15;  // every packet but CONNECT and PING

void putIp(std::vector<uint8_t>& out, uint32_t ip) {
    for (int shift = 24; shift >= 0; shift -= 8) out.push_back(uint8_t(ip >> shift));
}

void putPort(std::vector<uint8_t>& out, uint16_t port) {
    out.push_back(uint8_t(port >> 8));
    out.push_back(uint8_t(port));
}

uint32_t getIp(const uint8_t* p) {
    return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}

} // namespace

bool NatNegotiation::isNegotiation(const uint8_t* data, size_t size) {
    return size >= 6 && std::equal(kMagic, kMagic + 6, data);
}

NatNegotiation::NatNegotiation(const Game& game, const Address servers[2], uint32_t cookie, uint8_t index, Hooks hooks)
    : game_(game), servers_{servers[0], servers[1]}, cookie_(cookie), index_(index), hooks_(std::move(hooks)) {
    sendInits();
}

std::vector<uint8_t> NatNegotiation::header(uint8_t type) const {
    std::vector<uint8_t> out(kMagic, kMagic + 6);
    out.push_back(kVersion);
    out.push_back(type);
    putIp(out, cookie_);  // big-endian, as an address is
    return out;
}

void NatNegotiation::sendInits() {
    // Port type 0 from the game's socket to natneg1, 1 from our own to
    // natneg1, 2 from our own to natneg2; each until its acknowledgement.
    // Only type 2 carries the local port (the original learns it after the
    // first two).
    for (uint8_t type = 0; type < 3; ++type) {
        if (acked_[type]) continue;
        std::vector<uint8_t> p = header(kInit);
        p.push_back(type);
        p.push_back(index_);
        p.push_back(1);  // the game's socket is used
        putIp(p, hooks_.localAddress);
        putPort(p, type == 2 ? hooks_.gamePort : 0);
        p.insert(p.end(), game_.name.begin(), game_.name.end());
        p.push_back(0);
        const Address to = servers_[type == 2 ? 1 : 0];
        if (type == 0) {
            if (hooks_.sendFromGame) hooks_.sendFromGame(to, p);
        } else if (hooks_.own) {
            hooks_.own->send(to, p.data(), p.size());
        }
    }
}

void NatNegotiation::sendPing() {
    std::vector<uint8_t> p = header(kPing);
    putIp(p, remote_.ip);
    putPort(p, remote_.port);
    p.push_back(gotRemoteData_ ? 1 : 0);
    p.push_back(stage_ != Stage::Pinging ? 1 : 0);  // finished
    if (hooks_.sendFromGame) hooks_.sendFromGame(remote_, p);
}

void NatNegotiation::fail(int why) {
    if (result_ != Result::Waiting) return;
    result_ = Result::Failed;
    failure_ = why;
    core::logInfo("online: NAT negotiation failed (" + std::to_string(why) + ")");
}

void NatNegotiation::update(float seconds) {
    if (hooks_.own) {
        Address from;
        std::vector<uint8_t> data;
        while (hooks_.own->receive(from, data)) handle(from, data.data(), data.size());
    }
    if (result_ != Result::Waiting) return;
    timer_ += seconds;
    switch (stage_) {
        case Stage::Init:
            if (timer_ > kInitEvery) {
                timer_ = 0;
                if (++resends_ > kInitResends) return fail(2);
                sendInits();
            }
            break;
        case Stage::Acked:
            if (timer_ > kConnectWait) fail(1);
            break;
        case Stage::Pinging:
            if (timer_ > kPingEvery) {
                timer_ = 0;
                if (++resends_ > kPingResends) return fail(2);
                sendPing();
            }
            break;
        case Stage::Done:
            break;
    }
}

bool NatNegotiation::receive(const Address& from, const uint8_t* data, size_t size) {
    if (!isNegotiation(data, size) || size < 12) return false;
    const uint32_t cookie = getIp(data + 8);
    if (cookie != cookie_) return false;  // another negotiation's
    handle(from, data, size);
    return true;
}

void NatNegotiation::handle(const Address& from, const uint8_t* data, size_t size) {
    if (!isNegotiation(data, size) || size < 12 || getIp(data + 8) != cookie_ || result_ == Result::Failed) return;
    const uint8_t type = data[7];
    if (stage_ == Stage::Done && type != kPing) return;  // done: only the other's pings still answered
    if (type != kConnect && type != kPing && size < kShortest) return;
    switch (type) {
        case kInitAck:
            if (data[0x0c] <= 2) acked_[data[0x0c]] = true;
            if (stage_ == Stage::Init && acked_[0] && acked_[1] && acked_[2]) {
                stage_ = Stage::Acked;
                timer_ = 0;
            }
            return;
        case kErtTest: {
            // Echoed as ERT_ACK, from our own socket.
            std::vector<uint8_t> back(data, data + kShortest);
            back[7] = kErtAck;
            if (hooks_.own) hooks_.own->send(from, back.data(), back.size());
            return;
        }
        case kConnect: {
            if (size < 20) return;
            const uint8_t finished = data[0x13];
            if (finished == 1 || finished == 2) return fail(finished);
            if (finished != 0) return fail(3);
            remote_ = {getIp(data + 0x0c), uint16_t(data[0x10] << 8 | data[0x11])};
            std::vector<uint8_t> ack = header(kConnectAck);
            ack.resize(kShortest, 0);
            ack[0x0d] = index_;
            if (hooks_.own) hooks_.own->send(from, ack.data(), ack.size());
            if (stage_ == Stage::Init || stage_ == Stage::Acked) {
                stage_ = Stage::Pinging;
                timer_ = 0;
                resends_ = 0;
                sendPing();
            }
            return;
        }
        case kPing: {
            if (size < 20) return;
            remote_ = from;
            gotRemoteData_ = true;
            const bool gotYourData = data[0x12] != 0;
            if (!gotYourData) {
                sendPing();
                return;
            }
            if (stage_ != Stage::Done) {
                // Both sides have heard each other: done, at the ping's source.
                stage_ = Stage::Done;
                reached_ = from;
                result_ = Result::Done;
                core::logInfo("online: NAT negotiation reached " + toString(from));
                sendPing();
            } else if (data[0x13] == 0) {
                sendPing();
            }
            return;
        }
        default:
            return;
    }
}

} // namespace net::online
