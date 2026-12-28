#include "net/tcp_stream.h"

#include "net/network.h"

#include <atomic>
#include <deque>
#include <mutex>
#include <thread>

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cerrno>
#endif

namespace net {

namespace {

#if defined(_WIN32)
using Handle = SOCKET;
const Handle kNone = INVALID_SOCKET;
void closeHandle(Handle h) {
    closesocket(h);
}
bool wouldWait() {
    const int e = WSAGetLastError();
    return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS;
}
bool setNonBlocking(Handle h) {
    u_long on = 1;
    return ioctlsocket(h, FIONBIO, &on) == 0;
}
#else
using Handle = int;
const Handle kNone = -1;
void closeHandle(Handle h) {
    close(h);
}
bool wouldWait() {
    return errno == EWOULDBLOCK || errno == EAGAIN || errno == EINPROGRESS;
}
bool setNonBlocking(Handle h) {
    const int flags = fcntl(h, F_GETFL, 0);
    return flags >= 0 && fcntl(h, F_SETFL, flags | O_NONBLOCK) == 0;
}
#endif

#if defined(MSG_NOSIGNAL)
constexpr int kSendFlags = MSG_NOSIGNAL;  // a closed connection is an error, not a signal
#else
constexpr int kSendFlags = 0;
#endif

// Whether the socket is ready to write (`write`) or read, waiting not at all.
// A connection that failed counts as ready to write: Windows reports it in
// the error set, elsewhere it is writable; SO_ERROR then says which.
bool ready(Handle h, bool write) {
    fd_set set, failed;
    FD_ZERO(&set);
    FD_ZERO(&failed);
    FD_SET(h, &set);
    FD_SET(h, &failed);
    timeval none{};
    const int n = select(int(h) + 1, write ? nullptr : &set, write ? &set : nullptr, write ? &failed : nullptr, &none);
    return n > 0;
}

// Whether the connection was made (a failed one has no other end).
bool connectedNow(Handle h) {
    sockaddr_in peer{};
    socklen_t size = sizeof peer;
    return getpeername(h, reinterpret_cast<sockaddr*>(&peer), &size) == 0;
}

} // namespace

std::unique_ptr<TcpStream> TcpStream::connect(const Address& to, std::string* error) {
    if (!startNetwork(error)) return nullptr;
    const Handle h = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (h == kNone || !setNonBlocking(h)) {
        if (h != kNone) closeHandle(h);
        if (error) *error = "no TCP socket";
        return nullptr;
    }
#if defined(SO_NOSIGPIPE)
    const int on = 1;
    setsockopt(h, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
#endif
    sockaddr_in s{};
    s.sin_family = AF_INET;
    s.sin_port = htons(to.port);
    s.sin_addr.s_addr = htonl(to.ip);
    std::unique_ptr<TcpStream> stream(new TcpStream(intptr_t(h)));
    if (::connect(h, reinterpret_cast<const sockaddr*>(&s), sizeof s) == 0)
        stream->state_ = State::Open;
    else if (!wouldWait())
        stream->state_ = State::Closed;
    return stream;
}

TcpStream::~TcpStream() {
    close();
}

void TcpStream::close() {
    if (handle_ != intptr_t(kNone)) closeHandle(Handle(handle_));
    handle_ = intptr_t(kNone);
    state_ = State::Closed;
}

Stream::State TcpStream::state() {
    if (state_ == State::Connecting && ready(Handle(handle_), true)) {
        int failure = 0;
        socklen_t size = sizeof failure;
        getsockopt(Handle(handle_), SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&failure), &size);
        if (failure != 0 || !connectedNow(Handle(handle_)))
            close();
        else
            state_ = State::Open;
    }
    if (state_ == State::Open) flush();
    return state_;
}

bool TcpStream::send(const uint8_t* data, size_t size) {
    if (state_ == State::Closed) return false;
    waiting_.insert(waiting_.end(), data, data + size);
    if (state_ == State::Open) flush();
    return state_ != State::Closed;
}

void TcpStream::flush() {
    while (!waiting_.empty()) {
        const auto sent =
            ::send(Handle(handle_), reinterpret_cast<const char*>(waiting_.data()), int(waiting_.size()), kSendFlags);
        if (sent < 0) {
            if (!wouldWait()) close();
            return;
        }
        waiting_.erase(waiting_.begin(), waiting_.begin() + sent);
    }
}

size_t TcpStream::receive(std::vector<uint8_t>& to) {
    if (state() != State::Open) return 0;
    size_t total = 0;
    uint8_t chunk[4096];
    while (ready(Handle(handle_), false)) {
        const auto got = recv(Handle(handle_), reinterpret_cast<char*>(chunk), int(sizeof chunk), 0);
        if (got <= 0) {  // 0: the other end closed it
            if (got == 0 || !wouldWait()) close();
            break;
        }
        to.insert(to.end(), chunk, chunk + got);
        total += size_t(got);
    }
    return total;
}

namespace {

// One end of an in-memory pair: its own inbox, the other's to write to.
struct Pipe {
    std::mutex mutex;
    std::deque<uint8_t> bytes;
    bool closed = false;
};

class MemoryStream : public Stream {
public:
    MemoryStream(std::shared_ptr<Pipe> in, std::shared_ptr<Pipe> out) : in_(std::move(in)), out_(std::move(out)) {}
    ~MemoryStream() override { close(); }
    State state() override {
        std::lock_guard<std::mutex> lock(in_->mutex);
        return in_->closed && in_->bytes.empty() ? State::Closed : State::Open;
    }
    bool send(const uint8_t* data, size_t size) override {
        std::lock_guard<std::mutex> lock(out_->mutex);
        if (out_->closed) return false;
        out_->bytes.insert(out_->bytes.end(), data, data + size);
        return true;
    }
    size_t receive(std::vector<uint8_t>& to) override {
        std::lock_guard<std::mutex> lock(in_->mutex);
        const size_t n = in_->bytes.size();
        to.insert(to.end(), in_->bytes.begin(), in_->bytes.end());
        in_->bytes.clear();
        return n;
    }
    void close() override {
        for (Pipe* p : {in_.get(), out_.get()}) {
            std::lock_guard<std::mutex> lock(p->mutex);
            p->closed = true;
        }
    }

private:
    std::shared_ptr<Pipe> in_, out_;
};

} // namespace

std::pair<std::unique_ptr<Stream>, std::unique_ptr<Stream>> streamPair() {
    auto a = std::make_shared<Pipe>(), b = std::make_shared<Pipe>();
    return {std::make_unique<MemoryStream>(a, b), std::make_unique<MemoryStream>(b, a)};
}

struct HostLookup::State {
    std::atomic<bool> done{false};
    std::atomic<uint32_t> ip{0};
};

HostLookup::HostLookup(const std::string& host) : state_(std::make_shared<State>()) {
    // The thread keeps the state alive: a lookup let go unfinished runs out
    // on its own, the frame never waits for it. Not detached, which the
    // Switch 2 cannot do (it throws): kept, and joined by a later lookup once
    // it is done. (The list is never destroyed: a thread may still run.)
    struct Running {
        std::thread thread;
        std::shared_ptr<State> state;
    };
    static std::mutex lock;
    static auto* const running = new std::vector<Running>;
    const std::lock_guard<std::mutex> guard(lock);
    for (size_t i = running->size(); i-- > 0;) {
        if (!(*running)[i].state->done) continue;
        (*running)[i].thread.join();
        running->erase(running->begin() + ptrdiff_t(i));
    }
    running->push_back({std::thread([s = state_, host] {
                            s->ip = lookUpIpv4(host);
                            s->done = true;
                        }),
                        state_});
}

HostLookup::~HostLookup() = default;

bool HostLookup::done() const {
    return state_->done;
}

uint32_t HostLookup::ip() const {
    return state_->done ? state_->ip.load() : 0;
}

} // namespace net
