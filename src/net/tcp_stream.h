#pragma once

// TCP connections for the online services (the server list, the account
// server, the stats server): IPv4, never blocking, polled from the frame as
// the LAN game's datagrams are. `Stream` is what the services talk to, so
// tests can hand them an in-memory pair instead of a socket.

#include "net/udp_socket.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace net {

class Stream {
public:
    enum class State { Connecting, Open, Closed };

    virtual ~Stream() = default;
    // Where the connection is; a connection that failed or was closed by
    // either end is Closed and stays so.
    virtual State state() = 0;
    // Queues bytes to send, sent as the network takes them; false when the
    // connection is closed.
    virtual bool send(const uint8_t* data, size_t size) = 0;
    bool send(const std::string& text) { return send(reinterpret_cast<const uint8_t*>(text.data()), text.size()); }
    // Adds the bytes that have come to `to`; how many.
    virtual size_t receive(std::vector<uint8_t>& to) = 0;
    virtual void close() = 0;
};

class TcpStream : public Stream {
public:
    // Starts connecting to `to`; null with the reason in `error` when no
    // socket can be made. A refused or silent server shows later as Closed.
    static std::unique_ptr<TcpStream> connect(const Address& to, std::string* error);
    ~TcpStream() override;
    TcpStream(const TcpStream&) = delete;
    TcpStream& operator=(const TcpStream&) = delete;

    using Stream::send;
    State state() override;
    bool send(const uint8_t* data, size_t size) override;
    size_t receive(std::vector<uint8_t>& to) override;
    void close() override;

private:
    explicit TcpStream(intptr_t handle) : handle_(handle) {}
    void flush();

    intptr_t handle_;
    State state_ = State::Connecting;
    std::vector<uint8_t> waiting_;  // queued, not yet taken by the network
};

// Two in-memory streams joined to each other, already open (for tests):
// what one sends the other receives. Closing either closes both.
std::pair<std::unique_ptr<Stream>, std::unique_ptr<Stream>> streamPair();

// A host name being looked up, polled.
class NameLookup {
public:
    virtual ~NameLookup() = default;
    virtual bool done() const = 0;
    // Its IPv4 address, host byte order; 0 when the name is unknown (or not
    // done yet).
    virtual uint32_t ip() const = 0;
};

// A host name looked up on a thread of its own (the system's lookup may
// wait seconds). Letting it go never waits: an unfinished lookup ends on
// its own.
class HostLookup : public NameLookup {
public:
    explicit HostLookup(const std::string& host);
    ~HostLookup() override;
    HostLookup(const HostLookup&) = delete;
    HostLookup& operator=(const HostLookup&) = delete;

    bool done() const override;
    uint32_t ip() const override;

private:
    struct State;
    std::shared_ptr<State> state_;
};

} // namespace net
