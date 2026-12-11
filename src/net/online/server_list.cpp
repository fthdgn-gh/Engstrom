#include "net/online/server_list.h"

#include "core/log.h"

#include <algorithm>
#include <cstdlib>

namespace net::online {

namespace {

uint32_t getU32(const uint8_t* p) {
    return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}

uint16_t getU16(const uint8_t* p) {
    return uint16_t(p[0] << 8 | p[1]);
}

void putU32(std::vector<uint8_t>& out, uint32_t v) {
    for (int s = 24; s >= 0; s -= 8) out.push_back(uint8_t(v >> s));
}

// A NUL-terminated string at `at`: its end (past the NUL), 0 when not whole.
size_t stringEnd(const std::vector<uint8_t>& b, size_t at) {
    const auto it = std::find(b.begin() + std::ptrdiff_t(std::min(at, b.size())), b.end(), uint8_t(0));
    return it == b.end() ? 0 : size_t(it - b.begin()) + 1;
}

std::string text(const std::vector<uint8_t>& b, size_t at, size_t end) {
    return std::string(b.begin() + std::ptrdiff_t(at), b.begin() + std::ptrdiff_t(end - 1));
}

// Pushes over this size end the connection (the original's buffer).
constexpr size_t kMostMessage = 0x1000;
constexpr uint32_t kNoList = 2;  // the request's option: no list, pushes only

} // namespace

int ListedServer::number(const std::string& key, int otherwise) const {
    const auto it = values.find(key);
    return it == values.end() || it->second.empty() ? otherwise : std::atoi(it->second.c_str());
}

ServerList::ServerList(const Game& game, Connect connect, std::function<uint32_t()> random)
    : game_(game), connect_(std::move(connect)), random_(std::move(random)) {}

ServerList::~ServerList() = default;

void ServerList::makeChallenge(uint8_t c[8], const std::function<uint32_t()>& random) {
    const auto draw = [&] { return uint8_t((random ? random() : 0) % 93 + 33); };
    c[0] = draw();
    uint32_t parity = 0;
    for (int i = 1; i < 8; ++i) {
        parity ^= ((uint32_t(i) ^ c[i - 1] ^ c[0]) & 1) ^ uint32_t(c[i - 1] < c[0]) ^ uint32_t(c[0] < 0x4f);
        uint8_t v = draw();
        // Odd or even as the running parity says (kept printable).
        if ((v & 1) != parity) v = v == 125 ? 124 : uint8_t(v + 1);
        c[i] = v;
    }
}

std::vector<uint8_t> ServerList::request(const Game& game, const uint8_t challenge[8], const std::string& filter,
                                         const std::string& fieldList, uint32_t options) {
    std::vector<uint8_t> m = {0, 0, 0, 1, 3, 0, 0, 0, 0};
    for (int k = 0; k < 2; ++k) {
        m.insert(m.end(), game.name.begin(), game.name.end());
        m.push_back(0);
    }
    m.insert(m.end(), challenge, challenge + 8);
    m.insert(m.end(), filter.begin(), filter.end());
    m.push_back(0);
    m.insert(m.end(), fieldList.begin(), fieldList.end());
    m.push_back(0);
    putU32(m, options);
    m[0] = uint8_t(m.size() >> 8);
    m[1] = uint8_t(m.size());
    return m;
}

void ServerList::open(uint32_t options) {
    close();
    options_ = options;
    stream_ = connect_ ? connect_() : nullptr;
    if (!stream_) {
        core::logWarning("online: the server list could not be reached");
        failed_ = done_ = true;
        return;
    }
    makeChallenge(challenge_, random_);
    read_ = Read::Crypt;
    raw_.clear();
    plain_.clear();
    cipher_.reset();
    keys_.clear();
    popular_.clear();
    const std::vector<uint8_t> r = request(game_, challenge_, filter_, fieldList_, options);
    stream_->send(r.data(), r.size());
}

void ServerList::close() {
    if (stream_) stream_->close();
    stream_.reset();
    waiting_.clear();
}

void ServerList::search(const std::string& filter, const std::vector<std::string>& fields) {
    filter_ = filter;
    fieldList_.clear();
    for (const std::string& f : fields) fieldList_ += "\\" + f;
    servers_.clear();
    ourPublicIp_ = 0;
    failed_ = false;
    done_ = false;
    listing_ = true;
    open(0);
}

void ServerList::cancel() {
    close();
    listing_ = false;
    done_ = true;
}

void ServerList::queue(const std::vector<uint8_t>& message, uint32_t options) {
    // On the open connection, else on one of its own: with no list (one
    // game's keys) or a whole list request (a message), as the original.
    if (!stream_ || stream_->state() == Stream::State::Closed) open(options);
    if (stream_) waiting_.push_back(message);
}

void ServerList::askAgain(const Address& server) {
    // `00 09 01 ip port`: nine bytes, the length's two among them.
    std::vector<uint8_t> m = {0, 9, 1};
    putU32(m, server.ip);
    m.push_back(uint8_t(server.port >> 8));
    m.push_back(uint8_t(server.port));
    queue(m, kNoList);
}

void ServerList::sendTo(const Address& server, const std::vector<uint8_t>& payload) {
    std::vector<uint8_t> m;
    const size_t size = payload.size() + 9;
    m.push_back(uint8_t(size >> 8));
    m.push_back(uint8_t(size));
    m.push_back(2);
    putU32(m, server.ip);
    m.push_back(uint8_t(server.port >> 8));
    m.push_back(uint8_t(server.port));
    m.insert(m.end(), payload.begin(), payload.end());
    queue(m, 0);
}

void ServerList::update(float) {
    if (!stream_) return;
    const Stream::State state = stream_->state();
    if (state == Stream::State::Open && !waiting_.empty()) {
        for (const auto& m : waiting_) stream_->send(m.data(), m.size());
        waiting_.clear();
    }
    std::vector<uint8_t> got;
    stream_->receive(got);
    if (!got.empty()) {
        if (cipher_) {
            cipher_->decrypt(got.data(), got.size());
            plain_.insert(plain_.end(), got.begin(), got.end());
        } else {
            raw_.insert(raw_.end(), got.begin(), got.end());
        }
        parse();
    }
    if (stream_ && stream_->state() == Stream::State::Closed) {
        stream_.reset();
        if (listing_ && !done_) {
            core::logWarning("online: the server list's connection ended before the list");
            failed_ = true;
        }
        listing_ = false;
        done_ = true;
    }
}

void ServerList::parse() {
    if (read_ == Read::Crypt) {
        if (raw_.empty()) return;
        const size_t n = size_t(raw_[0] ^ 0xec) + 2;
        if (raw_.size() < n) return;
        const size_t s = size_t(raw_[n - 1] ^ 0xea);
        if (raw_.size() < n + s) return;
        const std::vector<uint8_t> salt(raw_.begin() + std::ptrdiff_t(n), raw_.begin() + std::ptrdiff_t(n + s));
        cipher_ = std::make_unique<GoaCipher>(game_.secretKey, challenge_, salt);
        plain_.assign(raw_.begin() + std::ptrdiff_t(n + s), raw_.end());
        raw_.clear();
        cipher_->decrypt(plain_.data(), plain_.size());
        read_ = Read::Header;
    }
    size_t at = 0;
    const auto consumed = [&] {
        plain_.erase(plain_.begin(), plain_.begin() + std::ptrdiff_t(at));
        at = 0;
    };
    while (true) {
        switch (read_) {
            case Read::Crypt:
                return;
            case Read::Header: {
                if (plain_.size() < 6) return;
                ourPublicIp_ = getU32(&plain_[0]);
                defaultPort_ = getU16(&plain_[4]);
                at = 6;
                consumed();
                if (defaultPort_ == 0xffff) {
                    core::logWarning("online: the server list refused the search");
                    failed_ = true;
                    cancel();
                    return;
                }
                read_ = (options_ & kNoList) ? Read::Pushes : Read::Keys;
                break;
            }
            case Read::Keys: {
                if (plain_.empty()) return;
                std::vector<Key> keys;
                size_t p = 1;
                for (int k = 0; k < plain_[0]; ++k) {
                    if (p >= plain_.size()) return;
                    const size_t end = stringEnd(plain_, p + 1);
                    if (!end) return;
                    keys.push_back({plain_[p], text(plain_, p + 1, end)});
                    p = end;
                }
                keys_ = std::move(keys);
                at = p;
                consumed();
                read_ = Read::Popular;
                break;
            }
            case Read::Popular: {
                if (plain_.empty()) return;
                std::vector<std::string> popular;
                size_t p = 1;
                for (int k = 0; k < plain_[0]; ++k) {
                    const size_t end = stringEnd(plain_, p);
                    if (!end) return;
                    popular.push_back(text(plain_, p, end));
                    p = end;
                }
                popular_ = std::move(popular);
                at = p;
                consumed();
                read_ = Read::Servers;
                break;
            }
            case Read::Servers: {
                ListedServer s;
                const long size = record(0, true, s);
                if (size == 0) return;
                if (size < 0) {
                    // The end: the list is whole; the connection closes.
                    done_ = true;
                    listing_ = false;
                    close();
                    return;
                }
                at = size_t(size);
                consumed();
                keep(std::move(s));
                break;
            }
            case Read::Pushes: {
                if (plain_.size() < 3) return;
                const size_t size = getU16(&plain_[0]);
                if (size < 3 || size > kMostMessage) {
                    core::logWarning("online: a bad message from the server list");
                    cancel();
                    return;
                }
                if (plain_.size() < size) return;
                const std::vector<uint8_t> m(plain_.begin(), plain_.begin() + std::ptrdiff_t(size));
                at = size;
                consumed();
                handlePush(m.data(), m.size());
                if (!stream_) return;
                break;
            }
        }
    }
}

long ServerList::record(size_t at, bool popularIndices, ListedServer& out) const {
    const std::vector<uint8_t>& b = plain_;
    size_t p = at;
    const auto need = [&](size_t n) { return p + n <= b.size(); };
    if (!need(5)) return 0;
    const uint8_t flags = b[p++];
    const uint32_t ip = getU32(&b[p]);
    p += 4;
    if (ip == 0xffffffffu) return -1;
    out.flags = flags;
    out.publicAddress = {ip, defaultPort_};
    out.privatePort = defaultPort_;
    if (flags & 0x10) {
        if (!need(2)) return 0;
        out.publicAddress.port = getU16(&b[p]);
        p += 2;
    }
    if (flags & 0x02) {
        if (!need(4)) return 0;
        out.privateIp = getU32(&b[p]);
        p += 4;
    }
    if (flags & 0x20) {
        if (!need(2)) return 0;
        out.privatePort = getU16(&b[p]);
        p += 2;
    }
    if (flags & 0x08) {
        if (!need(4)) return 0;
        p += 4;  // an address for ICMP pings (the game does not ping)
    }
    if (flags & 0x40) {
        for (const Key& k : keys_) {
            if (k.type == 1) {
                if (!need(1)) return 0;
                out.values[k.name] = std::to_string(b[p++]);
            } else if (k.type == 2) {
                if (!need(2)) return 0;
                out.values[k.name] = std::to_string(getU16(&b[p]));
                p += 2;
            } else {
                if (popularIndices) {
                    if (!need(1)) return 0;
                    const uint8_t i = b[p++];
                    if (i != 0xff) {
                        if (i < popular_.size()) out.values[k.name] = popular_[i];
                        continue;
                    }
                }
                const size_t end = stringEnd(b, p);
                if (!end) return 0;
                out.values[k.name] = text(b, p, end);
                p = end;
            }
        }
    }
    if (flags & 0x80) {
        while (true) {
            if (!need(1)) return 0;
            if (b[p] == 0) {
                ++p;
                break;
            }
            const size_t keyEnd = stringEnd(b, p);
            if (!keyEnd) return 0;
            const size_t valueEnd = stringEnd(b, keyEnd);
            if (!valueEnd) return 0;
            out.values[text(b, p, keyEnd)] = text(b, keyEnd, valueEnd);
            p = valueEnd;
        }
    }
    return long(p - at);
}

void ServerList::keep(ListedServer server) {
    for (size_t i = 0; i < servers_.size(); ++i) {
        if (servers_[i].publicAddress == server.publicAddress) {
            servers_[i] = std::move(server);
            if (changed) changed(i);
            return;
        }
    }
    servers_.push_back(std::move(server));
    if (changed) changed(servers_.size() - 1);
}

void ServerList::handlePush(const uint8_t* m, size_t size) {
    switch (m[2]) {
        case 1: {  // a key list
            const std::vector<uint8_t> saved = plain_;
            plain_.assign(m + 3, m + size);
            std::vector<Key> keys;
            size_t p = 1;
            for (int k = 0; !plain_.empty() && k < plain_[0]; ++k) {
                if (p >= plain_.size()) break;
                const size_t end = stringEnd(plain_, p + 1);
                if (!end) break;
                keys.push_back({plain_[p], text(plain_, p + 1, end)});
                p = end;
            }
            keys_ = std::move(keys);
            plain_ = saved;
            break;
        }
        case 2: {  // one game (its strings inline)
            const std::vector<uint8_t> saved = plain_;
            plain_.assign(m + 3, m + size);
            ListedServer s;
            const long got = record(0, false, s);
            plain_ = saved;
            if (got > 0) keep(std::move(s));
            break;
        }
        case 3:  // keep-alive: the message back, as it came
            if (stream_) stream_->send(m, size);
            break;
        case 4:  // a game gone
            if (size >= 9) {
                const Address gone{getU32(m + 3), getU16(m + 7)};
                servers_.erase(std::remove_if(servers_.begin(), servers_.end(),
                                              [&](const ListedServer& s) { return s.publicAddress == gone; }),
                               servers_.end());
            }
            break;
        default:
            break;
    }
}

} // namespace net::online
