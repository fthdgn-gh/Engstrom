#pragma once

// An in-memory network for the LAN tests: datagrams between endpoints by
// address, no sockets.

#include "net/udp_socket.h"

#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <utility>
#include <vector>

namespace test {

using net::Address;

// Datagrams between endpoints by address; a broadcast reaches every endpoint on
// its port, the sender's too (as on a real network). `drop` can lose any.
struct Network {
    struct Endpoint;
    std::map<std::pair<uint32_t, uint16_t>, Endpoint*> endpoints;
    std::function<bool(const Address& from, const Address& to, const std::vector<uint8_t>&)> drop;

    struct Endpoint : net::Datagrams {
        Network* network = nullptr;
        Address self;
        std::deque<std::pair<Address, std::vector<uint8_t>>> inbox;
        bool send(const Address& to, const uint8_t* data, size_t size) override {
            const std::vector<uint8_t> bytes(data, data + size);
            for (auto& [key, e] : network->endpoints) {
                const bool reaches =
                    to.ip == net::kBroadcastIp ? key.second == to.port : key == std::make_pair(to.ip, to.port);
                if (!reaches) continue;
                if (network->drop && network->drop(self, e->self, bytes)) continue;
                e->inbox.emplace_back(self, bytes);
            }
            return true;
        }
        bool receive(Address& from, std::vector<uint8_t>& data) override {
            if (inbox.empty()) return false;
            from = inbox.front().first;
            data = std::move(inbox.front().second);
            inbox.pop_front();
            return true;
        }
    };
};

} // namespace test
