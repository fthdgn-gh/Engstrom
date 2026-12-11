#pragma once

// What the online parts need of the network: names looked up, sockets of
// their own, connections. The system's, or stand-ins in tests.

#include "net/tcp_stream.h"
#include "net/udp_socket.h"

#include <cstdint>
#include <memory>
#include <string>

namespace net::online {

class Network {
public:
    virtual ~Network() = default;
    virtual std::unique_ptr<NameLookup> lookUp(const std::string& host) = 0;
    // A socket on any free port; null when none can be opened.
    virtual std::unique_ptr<Datagrams> openDatagrams() = 0;
    // A connection being made; null when it cannot even be started.
    virtual std::unique_ptr<Stream> connect(const Address& to) = 0;
};

// The system's network. `everyServerAt` (testing, dev builds): every
// server's name taken to be that address (0: names looked up).
class SystemNetwork : public Network {
public:
    explicit SystemNetwork(uint32_t everyServerAt = 0) : everyServerAt_(everyServerAt) {}
    std::unique_ptr<NameLookup> lookUp(const std::string& host) override;
    std::unique_ptr<Datagrams> openDatagrams() override;
    std::unique_ptr<Stream> connect(const Address& to) override;

private:
    uint32_t everyServerAt_;
};

} // namespace net::online
