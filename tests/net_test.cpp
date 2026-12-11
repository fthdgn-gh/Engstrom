// Net (src/net): addresses, redirects, SHA-256, the trusted certificates,
// UDP over the loopback.
// Offline; with ENGSTROM_NET_TEST_URL set, also a real HTTPS fetch of it
// (a developer's check, never in CI).

#include "net/fetch.h"
#include "net/sha256.h"
#include "net/udp_socket.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

} // namespace

int main(int argc, char** argv) {
    net::Url u;
    check(net::parseUrl("https://GitHub.com/a/b?c=1#x", u) && u.scheme == "https" && u.host == "github.com" &&
              u.port == 443 && u.target == "/a/b?c=1",
          "url: parts, the fragment left out");
    check(net::parseUrl("https://example.org:8443", u) && u.port == 8443 && u.target == "/", "url: a port, no path");
    check(!net::parseUrl("https://user@host/x", u) && !net::parseUrl("https://[::1]/x", u) &&
              !net::parseUrl("https://ho st/x", u) && !net::parseUrl("nothing", u) &&
              !net::parseUrl("https://h/a b", u),
          "url: odd ones refused");
    check(net::resolveUrl("https://a.org/x/y?q", "/z") == "https://a.org/z" &&
              net::resolveUrl("https://a.org/x/y", "z") == "https://a.org/x/z" &&
              net::resolveUrl("https://a.org/x", "https://b.org/w") == "https://b.org/w" &&
              net::resolveUrl("https://a.org/x", "//c.org/v") == "https://c.org/v",
          "url: a redirect's address");

    net::Sha256 sum;
    const std::string abc = "abc";
    sum.add(reinterpret_cast<const uint8_t*>(abc.data()), abc.size());
    check(sum.hex() == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "sha256: abc");

    // The trusted roots as shipped.
    const std::string bundlePath = argc > 1 ? argv[1] : "";
    std::ifstream in(bundlePath, std::ios::binary);
    const std::string bundle{std::istreambuf_iterator<char>(in), {}};
    std::string error;
    auto fetcher = net::httpsFetcher(bundle, &error);
    check(fetcher != nullptr, "https: the shipped certificates read");
    check(net::httpsFetcher("not a certificate", &error) == nullptr, "https: no roots, no fetcher");

    // UDP: two sockets on free ports, one datagram each way over the loopback.
    {
        std::string why;
        auto a = net::UdpSocket::open(0, true, &why), b = net::UdpSocket::open(0, false, &why);
        check(a && b && a->port() && b->port() != a->port(), "udp: two sockets on free ports");
        if (a && b) {
            constexpr uint32_t kLoopback = 0x7f000001;
            net::Address from;
            std::vector<uint8_t> got;
            check(!b->receive(from, got), "udp: nothing waiting, no wait");
            const uint8_t hello[] = {0xdd, 1, 2, 3};
            check(a->send({kLoopback, b->port()}, hello, sizeof hello), "udp: sent");
            bool arrived = false;
            for (int i = 0; i < 1000 && !arrived; ++i) arrived = b->receive(from, got);
            check(arrived && got == std::vector<uint8_t>(hello, hello + 4) && from.port == a->port() &&
                      from.ip == kLoopback,
                  "udp: the datagram and its sender");
            check(net::toString({0xc0a8010f, 8667}) == "192.168.1.15:8667", "udp: an address for the log");
        }
    }

    if (const char* url = std::getenv("ENGSTROM_NET_TEST_URL"); url && fetcher) {
        std::string body;
        const bool ok = net::fetchText(*fetcher, url, 4 * 1024 * 1024, body, &error);
        std::printf("  fetched %s: %s, %zu bytes\n", url, ok ? "ok" : error.c_str(), body.size());
        check(ok && !body.empty(), "https: a real fetch");
        check(!net::fetchText(*fetcher, "https://expired.badssl.com/", 1024 * 1024, body, &error),
              "https: an expired certificate refused");
        std::printf("  (%s)\n", error.c_str());
        check(!net::fetchText(*fetcher, "https://wrong.host.badssl.com/", 1024 * 1024, body, &error),
              "https: a certificate for another name refused");
        std::printf("  (%s)\n", error.c_str());
    }

    std::printf(failures ? "%d failure(s)\n" : "passed (0 failure(s))\n", failures);
    return failures ? 1 : 0;
}
