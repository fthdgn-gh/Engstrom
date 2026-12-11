// The online services' TCP: a real connection over loopback (a listener made
// here), the in-memory pair, a refused connection, a name lookup.

#include "net/tcp_stream.h"

#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

#if defined(_WIN32)
using Handle = SOCKET;
void closeHandle(Handle h) {
    closesocket(h);
}
#else
using Handle = int;
void closeHandle(Handle h) {
    close(h);
}
#endif

constexpr uint32_t kLoopback = 0x7f000001;

// Polls until `done` or about five seconds have gone (Windows tries a
// refused connection again for about two).
template <class F>
bool within(F done) {
    for (int i = 0; i < 500; ++i) {
        if (done()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}

std::string text(const std::vector<uint8_t>& v) {
    return std::string(v.begin(), v.end());
}

} // namespace

int main() {
    using net::Stream;

    {  // in-memory pair
        auto [a, b] = net::streamPair();
        check(a->state() == Stream::State::Open, "pair: open");
        a->send(std::string("\\lc\\1\\final\\"));
        std::vector<uint8_t> got;
        b->receive(got);
        check(text(got) == "\\lc\\1\\final\\", "pair: what one sends the other receives");
        b->close();
        check(a->state() == Stream::State::Closed && !a->send(std::string("x")), "pair: closing one closes both");
    }

    std::string error;
    if (!net::TcpStream::connect({kLoopback, 9}, &error) && !error.empty()) {
        std::printf("no network here (%s): skipping the socket checks\n", error.c_str());
        return failures ? 1 : 0;
    }

    {  // loopback: a listener on a free port, a stream to it, both ways
        const Handle listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        sockaddr_in at{};
        at.sin_family = AF_INET;
        at.sin_addr.s_addr = htonl(kLoopback);
        bind(listener, reinterpret_cast<sockaddr*>(&at), sizeof at);
        socklen_t size = sizeof at;
        getsockname(listener, reinterpret_cast<sockaddr*>(&at), &size);
        listen(listener, 1);
        const uint16_t port = ntohs(at.sin_port);

        auto stream = net::TcpStream::connect({kLoopback, port}, &error);
        check(stream != nullptr, "loopback: connecting");
        stream->send(std::string("hello"));  // queued until open
        const Handle server = accept(listener, nullptr, nullptr);
        check(within([&] { return stream->state() == Stream::State::Open; }), "loopback: open");
        char buffer[16] = {};
        int got = 0;
        within([&] {
            const auto n = recv(server, buffer + got, int(sizeof buffer) - got - 1, 0);
            if (n > 0) got += int(n);
            return got >= 5;
        });
        check(std::string(buffer) == "hello", "loopback: queued bytes sent once open");
        send(server, "\\challenge\\X\\final\\", 19, 0);
        std::vector<uint8_t> in;
        within([&] {
            stream->receive(in);
            return in.size() >= 19;
        });
        check(text(in) == "\\challenge\\X\\final\\", "loopback: bytes received");
        closeHandle(server);
        check(within([&] {
                  stream->receive(in);
                  return stream->state() == Stream::State::Closed;
              }),
              "loopback: the server closing shows as Closed");
        closeHandle(listener);

        auto refused = net::TcpStream::connect({kLoopback, port}, &error);
        check(within([&] { return refused->state() == Stream::State::Closed; }),
              "loopback: a refused connection is Closed");
    }

    {  // name lookup
        net::HostLookup local("localhost");
        check(within([&] { return local.done(); }) && local.ip() == kLoopback, "lookup: localhost");
        net::HostLookup none("no-such-host.invalid");
        check(within([&] { return none.done(); }) && none.ip() == 0, "lookup: an unknown name gives 0");
    }

    std::printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
