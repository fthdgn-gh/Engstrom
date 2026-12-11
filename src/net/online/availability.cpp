#include "net/online/availability.h"

namespace net::online {

Availability::Availability(const Game& game, Datagrams& socket, const Address& server)
    : game_(game), socket_(socket), server_(server) {
    if (server_.ip == 0)
        result_ = Result::Available;  // no server to ask: the original goes on
    else
        ask();
}

std::vector<uint8_t> Availability::question() const {
    std::vector<uint8_t> q = {0x09, 0, 0, 0, 0};
    q.insert(q.end(), game_.name.begin(), game_.name.end());
    q.push_back(0);
    return q;
}

void Availability::ask() {
    const auto q = question();
    socket_.send(server_, q.data(), q.size());
    sinceSent_ = 0;
}

void Availability::update(float seconds) {
    if (result_ != Result::Waiting) return;
    Address from;
    std::vector<uint8_t> data;
    while (socket_.receive(from, data)) {
        // FE FD 09, then a big-endian status: bit 0 down, bit 1 down for now.
        if (from != server_ || data.size() < 7 || data[0] != 0xfe || data[1] != 0xfd || data[2] != 0x09) continue;
        const uint8_t status = data[6];
        result_ = status & 1 ? Result::Unavailable : status & 2 ? Result::TemporarilyUnavailable : Result::Available;
        return;
    }
    sinceSent_ += seconds;
    if (sinceSent_ <= kResendEvery) return;
    if (resends_ == kResends) {
        result_ = Result::Available;
        return;
    }
    ++resends_;
    ask();
}

} // namespace net::online
