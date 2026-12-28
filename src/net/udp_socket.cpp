#include "net/udp_socket.h"

#include "net/network.h"

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cerrno>
#include <cstring>
#endif

namespace net {

namespace {

#if defined(MSG_DONTWAIT)
constexpr int kNoWait = MSG_DONTWAIT;  // also per call, where the system has it
#else
constexpr int kNoWait = 0;
#endif

#if defined(_WIN32)
using Handle = SOCKET;
const Handle kNone = INVALID_SOCKET;
void closeHandle(Handle h) {
    closesocket(h);
}
// A datagram the other end refused (ICMP port unreachable) shows on Windows as
// an error on the next receive; it is not this socket failing.
bool refusedEarlier() {
    return WSAGetLastError() == WSAECONNRESET;
}
// The last call's failure, for a message; whether it was an address in use.
std::string lastError() {
    return "error " + std::to_string(WSAGetLastError());
}
bool addressInUse() {
    return WSAGetLastError() == WSAEADDRINUSE;
}
#else
using Handle = int;
const Handle kNone = -1;
void closeHandle(Handle h) {
    close(h);
}
bool refusedEarlier() {
    return errno == ECONNREFUSED;
}
std::string lastError() {
    return std::string(std::strerror(errno)) + " (errno " + std::to_string(errno) + ")";
}
bool addressInUse() {
    return errno == EADDRINUSE;
}
#endif

sockaddr_in toSockaddr(const Address& a) {
    sockaddr_in s{};
    s.sin_family = AF_INET;
    s.sin_port = htons(a.port);
    s.sin_addr.s_addr = htonl(a.ip);
    return s;
}

} // namespace

std::string toString(const Address& a) {
    return std::to_string(a.ip >> 24) + "." + std::to_string((a.ip >> 16) & 0xff) + "." +
           std::to_string((a.ip >> 8) & 0xff) + "." + std::to_string(a.ip & 0xff) + ":" + std::to_string(a.port);
}

uint32_t localAddressToward(uint32_t ip) {
    if (!startNetwork(nullptr)) return 0;
    // A UDP socket "connected" picks its route and source without sending.
    const Handle h = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (h == kNone) return 0;
    uint32_t local = 0;
    const sockaddr_in to = toSockaddr({ip, 9});
    if (connect(h, reinterpret_cast<const sockaddr*>(&to), sizeof to) == 0) {
        sockaddr_in self{};
        socklen_t size = sizeof self;
        if (getsockname(h, reinterpret_cast<sockaddr*>(&self), &size) == 0) local = ntohl(self.sin_addr.s_addr);
    }
    closeHandle(h);
    return local;
}

std::unique_ptr<UdpSocket> UdpSocket::open(uint16_t port, bool broadcast, std::string* error) {
    if (!startNetwork(error)) return nullptr;
    const Handle h = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (h == kNone) {
        if (error) *error = "no UDP socket: " + lastError();
        return nullptr;
    }
    const int on = 1;
    if (broadcast && setsockopt(h, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&on), sizeof on) != 0) {
        if (error) *error = "the socket cannot broadcast: " + lastError();
        closeHandle(h);
        return nullptr;
    }
    // Never waiting: on every system (not all have MSG_DONTWAIT).
#if defined(_WIN32)
    u_long nonBlocking = 1;
    ioctlsocket(h, FIONBIO, &nonBlocking);
#else
    if (const int modes = fcntl(h, F_GETFL, 0); modes >= 0) fcntl(h, F_SETFL, modes | O_NONBLOCK);
#endif
    sockaddr_in local = toSockaddr({0, port});
    if (bind(h, reinterpret_cast<const sockaddr*>(&local), sizeof local) != 0) {
        // (Read before closing: that may change the error.)
        if (error) {
            *error = addressInUse() ? "port " + std::to_string(port) + " is taken"
                                    : "port " + std::to_string(port) + " cannot be used: " + lastError();
        }
        closeHandle(h);
        return nullptr;
    }
    sockaddr_in bound{};
    socklen_t size = sizeof bound;
    if (getsockname(h, reinterpret_cast<sockaddr*>(&bound), &size) == 0) port = ntohs(bound.sin_port);
    return std::unique_ptr<UdpSocket>(new UdpSocket(intptr_t(h), port));
}

UdpSocket::~UdpSocket() {
    closeHandle(Handle(handle_));
}

bool UdpSocket::send(const Address& to, const uint8_t* data, size_t size) {
    const sockaddr_in s = toSockaddr(to.ip == 0xffffffffu ? Address{broadcastAddress(), to.port} : to);
    const int flags = kNoWait;
    const long long sent = sendto(Handle(handle_), reinterpret_cast<const char*>(data), int(size), flags,
                                  reinterpret_cast<const sockaddr*>(&s), sizeof s);
    return sent == static_cast<long long>(size);
}

bool UdpSocket::receive(Address& from, std::vector<uint8_t>& data) {
    // The largest datagram the game sends is far below this.
    constexpr int kMost = 2048;
    data.resize(kMost);
    const int flags = kNoWait;
    for (;;) {
        sockaddr_in s{};
        socklen_t size = sizeof s;
        const auto got = recvfrom(Handle(handle_), reinterpret_cast<char*>(data.data()), kMost, flags,
                                  reinterpret_cast<sockaddr*>(&s), &size);
        if (got < 0 && refusedEarlier()) continue;
        if (got < 0) {
            data.clear();
            return false;
        }
        data.resize(size_t(got));
        from = {ntohl(s.sin_addr.s_addr), ntohs(s.sin_port)};
        return true;
    }
}

} // namespace net
