#include "net/online/online_network.h"

namespace net::online {

namespace {

class Known : public NameLookup {
public:
    explicit Known(uint32_t ip) : ip_(ip) {}
    bool done() const override { return true; }
    uint32_t ip() const override { return ip_; }

private:
    uint32_t ip_;
};

} // namespace

std::unique_ptr<NameLookup> SystemNetwork::lookUp(const std::string& host) {
    if (everyServerAt_) return std::make_unique<Known>(everyServerAt_);
    return std::make_unique<HostLookup>(host);
}

std::unique_ptr<Datagrams> SystemNetwork::openDatagrams() {
    return UdpSocket::open(0, false, nullptr);
}

std::unique_ptr<Stream> SystemNetwork::connect(const Address& to) {
    return TcpStream::connect(to, nullptr);
}

} // namespace net::online
