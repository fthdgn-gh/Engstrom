// net::httpsFetcher: HTTP/1.1 GETs over TLS (Mbed TLS) on the target's own
// sockets. Redirects followed (https only); Content-Length, chunked or to the
// connection's end; a generic User-Agent, nothing about the player or the
// machine.

#include "net/fetch.h"
#include "net/network.h"

#include "core/text.h"

#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/error.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include <psa/crypto.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <vector>

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
using Socket = SOCKET;
constexpr Socket kNoSocket = INVALID_SOCKET;
#define closeSocket closesocket
#else
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
using Socket = int;
constexpr Socket kNoSocket = -1;
#define closeSocket close
#endif

namespace net {

namespace {

constexpr int kTimeoutSeconds = 30;
constexpr int kMaxRedirects = 5;
constexpr size_t kMaxHeader = 64 * 1024;
constexpr const char* kUserAgent = "Engstrom";  // nothing about the player or the machine

std::string tlsError(int code) {
    char text[160];
    mbedtls_strerror(code, text, sizeof text);
    return text;
}

Socket connectTo(const std::string& host, int port, std::string* error) {
#if defined(__PROSPERO__)
    // (Not getaddrinfo there: net/network.h.)
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(uint16_t(port));
    address.sin_addr.s_addr = htonl(lookUpIpv4(host, error));
    if (address.sin_addr.s_addr == 0) return kNoSocket;
    addrinfo one{};
    one.ai_family = AF_INET;
    one.ai_socktype = SOCK_STREAM;
    one.ai_addr = reinterpret_cast<sockaddr*>(&address);
    one.ai_addrlen = sizeof address;
    addrinfo* const found = &one;
#else
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* found = nullptr;
    if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &found) != 0 || !found) {
        if (error) *error = "cannot find " + host;
        return kNoSocket;
    }
#endif
    Socket s = kNoSocket;
    for (addrinfo* a = found; a && s == kNoSocket; a = a->ai_next) {
        s = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (s == kNoSocket) continue;
#if defined(_WIN32)
        const DWORD ms = kTimeoutSeconds * 1000;
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&ms), sizeof ms);
        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&ms), sizeof ms);
#else
        timeval tv{};
        tv.tv_sec = kTimeoutSeconds;
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
#endif
#if defined(SO_NOSIGPIPE)
        const int one = 1;
        setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
        if (connect(s, a->ai_addr, socklen_t(a->ai_addrlen)) != 0) {
            closeSocket(s);
            s = kNoSocket;
        }
    }
#if !defined(__PROSPERO__)
    freeaddrinfo(found);
#endif
    if (s == kNoSocket && error) *error = "cannot connect to " + host;
    return s;
}

int sendTo(void* context, const unsigned char* data, size_t size) {
    const Socket s = *static_cast<Socket*>(context);
    // A peer gone must not end the program (SIGPIPE).
#if defined(MSG_NOSIGNAL)
    constexpr int kFlags = MSG_NOSIGNAL;
#else
    constexpr int kFlags = 0;
#endif
    const int n = int(send(s, reinterpret_cast<const char*>(data), int(std::min<size_t>(size, 1 << 20)), kFlags));
    return n < 0 ? MBEDTLS_ERR_SSL_INTERNAL_ERROR : n;
}

int receiveFrom(void* context, unsigned char* data, size_t size) {
    const Socket s = *static_cast<Socket*>(context);
    const int n = int(recv(s, reinterpret_cast<char*>(data), int(std::min<size_t>(size, 1 << 20)), 0));
    return n < 0 ? MBEDTLS_ERR_SSL_INTERNAL_ERROR : n;  // 0: the peer closed
}

// One TLS connection.
class Connection {
public:
    Connection(const mbedtls_x509_crt& roots, mbedtls_ctr_drbg_context& random) {
        mbedtls_ssl_init(&ssl_);
        mbedtls_ssl_config_init(&config_);
        mbedtls_ssl_config_defaults(&config_, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                    MBEDTLS_SSL_PRESET_DEFAULT);
        mbedtls_ssl_conf_authmode(&config_, MBEDTLS_SSL_VERIFY_REQUIRED);
        mbedtls_ssl_conf_ca_chain(&config_, const_cast<mbedtls_x509_crt*>(&roots), nullptr);
        mbedtls_ssl_conf_rng(&config_, mbedtls_ctr_drbg_random, &random);
    }
    ~Connection() {
        if (socket_ != kNoSocket) {
            mbedtls_ssl_close_notify(&ssl_);
            closeSocket(socket_);
        }
        mbedtls_ssl_free(&ssl_);
        mbedtls_ssl_config_free(&config_);
    }

    bool open(const Url& url, std::string* error) {
        socket_ = connectTo(url.host, url.port, error);
        if (socket_ == kNoSocket) return false;
        int r = mbedtls_ssl_setup(&ssl_, &config_);
        if (r == 0) r = mbedtls_ssl_set_hostname(&ssl_, url.host.c_str());  // the name checked, and SNI
        if (r != 0) return fail(error, "TLS: " + tlsError(r));
        mbedtls_ssl_set_bio(&ssl_, &socket_, sendTo, receiveFrom, nullptr);
        while ((r = mbedtls_ssl_handshake(&ssl_)) != 0) {
            if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
            if (r == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED)
                return fail(error, url.host + ": its certificate is not trusted");
            return fail(error, url.host + ": " + tlsError(r));
        }
        return true;
    }

    bool write(const std::string& text, std::string* error) {
        size_t done = 0;
        while (done < text.size()) {
            const int r = mbedtls_ssl_write(&ssl_, reinterpret_cast<const unsigned char*>(text.data()) + done,
                                            text.size() - done);
            if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
            if (r < 0) return fail(error, "cannot send: " + tlsError(r));
            done += size_t(r);
        }
        return true;
    }

    // Bytes into `out`; 0 at the end; -1 on an error.
    int read(uint8_t* out, size_t size, std::string* error) {
        for (;;) {
            const int r = mbedtls_ssl_read(&ssl_, out, size);
            if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
#if defined(MBEDTLS_SSL_PROTO_TLS1_3)
            if (r == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) continue;
#endif
            if (r == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY || r == 0) return 0;
            if (r < 0) {
                fail(error, "the connection broke: " + tlsError(r));
                return -1;
            }
            return r;
        }
    }

private:
    static bool fail(std::string* error, const std::string& why) {
        if (error) *error = why;
        return false;
    }
    mbedtls_ssl_context ssl_;
    mbedtls_ssl_config config_;
    Socket socket_ = kNoSocket;
};

// Reads from a connection with a buffer: lines for the head, then the body.
class Reader {
public:
    Reader(Connection& c, std::string* error) : c_(c), error_(error) {}
    // A line without its CRLF; false at the end or on an error.
    bool line(std::string& out) {
        out.clear();
        for (;;) {
            if (at_ == buffer_.size() && !fill()) return false;
            const char ch = char(buffer_[at_++]);
            if (ch == '\n') {
                if (!out.empty() && out.back() == '\r') out.pop_back();
                return true;
            }
            out += ch;
            if (out.size() > kMaxHeader) return false;
        }
    }
    // Up to `size` bytes; 0 at the end, -1 on an error.
    long some(uint8_t* out, size_t size) {
        if (at_ == buffer_.size() && !fill()) return ended_ ? 0 : -1;
        const size_t n = std::min(size, buffer_.size() - at_);
        std::memcpy(out, buffer_.data() + at_, n);
        at_ += n;
        return long(n);
    }

private:
    bool fill() {
        buffer_.resize(16 * 1024);
        const int r = c_.read(buffer_.data(), buffer_.size(), error_);
        if (r <= 0) {
            ended_ = r == 0;
            buffer_.clear();
            at_ = 0;
            return false;
        }
        buffer_.resize(size_t(r));
        at_ = 0;
        return true;
    }
    Connection& c_;
    std::string* error_;
    std::vector<uint8_t> buffer_;
    size_t at_ = 0;
    bool ended_ = false;
};

class HttpsFetcher : public Fetcher {
public:
    bool init(const std::string& caBundle, std::string* error) {
        mbedtls_x509_crt_init(&roots_);
        mbedtls_entropy_init(&entropy_);
        mbedtls_ctr_drbg_init(&random_);
        inited_ = true;
        static std::once_flag psa;
        std::call_once(psa, [] { psa_crypto_init(); });  // (TLS 1.3 needs it)
        static const char personal[] = "engstrom fetch";
        int r = mbedtls_ctr_drbg_seed(&random_, mbedtls_entropy_func, &entropy_,
                                      reinterpret_cast<const unsigned char*>(personal), sizeof personal - 1);
        if (r != 0) {
            if (error) *error = "no random source: " + tlsError(r);
            return false;
        }
        // The PEM text with its ending NUL, as Mbed TLS wants it; a bad
        // certificate among many is skipped (r > 0), none at all fails.
        r = mbedtls_x509_crt_parse(&roots_, reinterpret_cast<const unsigned char*>(caBundle.c_str()),
                                   caBundle.size() + 1);
        if (r < 0 || roots_.version == 0) {
            if (error) *error = "the trusted certificates cannot be read";
            return false;
        }
        return true;
    }
    ~HttpsFetcher() override {
        if (!inited_) return;
        mbedtls_x509_crt_free(&roots_);
        mbedtls_ctr_drbg_free(&random_);
        mbedtls_entropy_free(&entropy_);
    }

    bool get(const std::string& start, const Sink& sink, const Progress& progress, uint64_t maxBytes,
             std::string* error) override {
        if (!startNetwork(error)) return false;
        std::string url = start;
        for (int hop = 0; hop <= kMaxRedirects; ++hop) {
            Url u;
            if (!parseUrl(url, u) || u.scheme != "https") return fail(error, "not an https:// address: " + url);
            Connection c(roots_, random_);
            if (!c.open(u, error)) return false;
            const std::string host = u.port == 443 ? u.host : u.host + ":" + std::to_string(u.port);
            if (!c.write("GET " + u.target + " HTTP/1.1\r\nHost: " + host + "\r\nUser-Agent: " + kUserAgent +
                             "\r\nAccept: */*\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n",
                         error))
                return false;
            Reader in(c, error);
            std::string line;
            if (!in.line(line) || line.compare(0, 5, "HTTP/") != 0 || line.size() < 12)
                return fail(error, u.host + ": no HTTP answer");
            const int status = std::atoi(line.c_str() + 9);
            std::string location, encoding;
            long long length = -1;
            for (;;) {
                if (!in.line(line)) return fail(error, u.host + ": the answer is cut short");
                if (line.empty()) break;
                const size_t colon = line.find(':');
                if (colon == std::string::npos) continue;
                const std::string key = core::toLower(line.substr(0, colon));
                std::string value = line.substr(colon + 1);
                value.erase(0, value.find_first_not_of(" \t"));
                if (key == "location") location = value;
                if (key == "transfer-encoding") encoding = core::toLower(value);
                if (key == "content-length") length = std::atoll(value.c_str());
            }
            if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
                if (location.empty()) return fail(error, u.host + ": a redirect to nowhere");
                url = resolveUrl(url, location);
                continue;
            }
            if (status != 200) return fail(error, u.host + ": HTTP " + std::to_string(status));
            if (length >= 0 && uint64_t(length) > maxBytes) return fail(error, "too large");
            return body(in, encoding.find("chunked") != std::string::npos, length, sink, progress, maxBytes, error);
        }
        return fail(error, "too many redirects");
    }

private:
    static bool fail(std::string* error, const std::string& why) {
        if (error) *error = why;
        return false;
    }

    static bool body(Reader& in, bool chunked, long long length, const Sink& sink, const Progress& progress,
                     uint64_t maxBytes, std::string* error) {
        std::vector<uint8_t> piece(16 * 1024);
        uint64_t done = 0;
        const uint64_t total = length > 0 ? uint64_t(length) : 0;
        // `left` bytes (or to the end when -1) handed on.
        const auto pass = [&](long long left) {
            while (left != 0) {
                const size_t want =
                    left < 0 ? piece.size() : size_t(std::min<long long>(left, (long long)piece.size()));
                const long n = in.some(piece.data(), want);
                if (n < 0) return fail(error, error && !error->empty() ? *error : "the connection broke");
                if (n == 0) return left < 0 ? true : fail(error, "the download is cut short");
                done += uint64_t(n);
                if (done > maxBytes) return fail(error, "too large");
                if (!sink(piece.data(), size_t(n))) return fail(error, "stopped");
                if (progress) progress(done, total);
                if (left > 0) left -= n;
            }
            return true;
        };
        if (!chunked) return pass(length);
        std::string line;
        for (;;) {
            if (!in.line(line)) return fail(error, "the download is cut short");
            const long long size = std::strtoll(line.c_str(), nullptr, 16);
            if (size < 0) return fail(error, "a broken chunk");
            if (size == 0) return true;
            if (!pass(size) || !in.line(line)) return false;
        }
    }

    mbedtls_x509_crt roots_;
    mbedtls_entropy_context entropy_;
    mbedtls_ctr_drbg_context random_;
    bool inited_ = false;
};

} // namespace

std::unique_ptr<Fetcher> httpsFetcher(const std::string& caBundle, std::string* error) {
    auto f = std::make_unique<HttpsFetcher>();
    if (!f->init(caBundle, error)) return nullptr;
    return f;
}

bool fetchText(Fetcher& fetcher, const std::string& url, uint64_t maxBytes, std::string& out, std::string* error) {
    out.clear();
    return fetcher.get(
        url,
        [&](const uint8_t* data, size_t size) {
            out.append(reinterpret_cast<const char*>(data), size);
            return true;
        },
        {}, maxBytes, error);
}

bool parseUrl(const std::string& url, Url& out) {
    const size_t scheme = url.find("://");
    if (scheme == std::string::npos) return false;
    out.scheme = core::toLower(url.substr(0, scheme));
    const size_t hostAt = scheme + 3;
    const size_t pathAt = url.find_first_of("/?#", hostAt);
    std::string authority = url.substr(hostAt, pathAt == std::string::npos ? std::string::npos : pathAt - hostAt);
    if (authority.empty() || authority.find('@') != std::string::npos || authority.front() == '[') return false;
    out.port = out.scheme == "https" ? 443 : 80;
    if (const size_t colon = authority.find(':'); colon != std::string::npos) {
        out.port = std::atoi(authority.c_str() + colon + 1);
        authority.resize(colon);
        if (out.port <= 0 || out.port > 65535) return false;
    }
    for (const char c : authority) {
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-')) return false;
    }
    out.host = core::toLower(authority);
    out.target = pathAt == std::string::npos ? "/" : url.substr(pathAt);
    if (const size_t hash = out.target.find('#'); hash != std::string::npos) out.target.resize(hash);
    if (out.target.empty() || out.target.front() != '/') out.target.insert(0, "/");
    for (const char c : out.target) {
        if (static_cast<unsigned char>(c) <= 0x20 || static_cast<unsigned char>(c) >= 0x7f) return false;
    }
    return true;
}

std::string resolveUrl(const std::string& base, const std::string& location) {
    if (location.find("://") != std::string::npos) return location;
    Url b;
    if (!parseUrl(base, b)) return location;
    const std::string origin =
        b.scheme + "://" + b.host + (b.port == 443 || b.port == 80 ? "" : ":" + std::to_string(b.port));
    if (location.compare(0, 2, "//") == 0) return b.scheme + ":" + location;
    if (!location.empty() && location.front() == '/') return origin + location;
    std::string dir = b.target.substr(0, b.target.find('?'));
    dir.resize(dir.rfind('/') + 1);
    return origin + dir + location;
}

} // namespace net
