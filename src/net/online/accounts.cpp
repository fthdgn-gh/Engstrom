#include "net/online/accounts.h"

// docs/formats/online.md, "Accounts".

#include "core/log.h"

#include <mbedtls/md5.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace net::online {

std::string field(const Fields& fields, const std::string& key) {
    for (const auto& [k, v] : fields) {
        if (k == key) return v;
    }
    return {};
}

Fields parseFields(const std::string& message) {
    Fields out;
    size_t at = 0;
    while (at < message.size() && message[at] == '\\') {
        const size_t keyEnd = message.find('\\', at + 1);
        if (keyEnd == std::string::npos) break;
        size_t valueEnd = message.find('\\', keyEnd + 1);
        if (valueEnd == std::string::npos) valueEnd = message.size();
        out.emplace_back(message.substr(at + 1, keyEnd - at - 1), message.substr(keyEnd + 1, valueEnd - keyEnd - 1));
        at = valueEnd;
    }
    return out;
}

std::string AccountConnection::md5Hex(const std::string& text) {
    unsigned char sum[16];
    mbedtls_md5(reinterpret_cast<const unsigned char*>(text.data()), text.size(), sum);
    static const char kHex[] = "0123456789abcdef";
    std::string out;
    for (const unsigned char b : sum) {
        out += kHex[b >> 4];
        out += kHex[b & 15];
    }
    return out;
}

std::string AccountConnection::loginHash(const std::string& password, const std::string& user, const std::string& first,
                                         const std::string& second) {
    const std::string pw = md5Hex(password);
    return md5Hex(pw + std::string(48, ' ') + user + first + second + pw);
}

std::string AccountConnection::encodePassword(const std::string& password) {
    // Each byte XORed with a minimal-standard generator's draw (seeded with
    // "gspy"), then base64 with '[' ']' and '_' for padding.
    uint32_t seed = 0x79707367u;
    std::vector<uint8_t> bytes;
    for (const char c : password) {
        seed = uint32_t((uint64_t(seed) * 16807u) % 0x7fffffffu);
        bytes.push_back(uint8_t(uint8_t(c) ^ (seed % 255)));
    }
    static const char kDigits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789[]";
    std::string out;
    for (size_t i = 0; i < bytes.size(); i += 3) {
        const size_t n = std::min<size_t>(3, bytes.size() - i);
        uint32_t v = uint32_t(bytes[i]) << 16;
        if (n > 1) v |= uint32_t(bytes[i + 1]) << 8;
        if (n > 2) v |= bytes[i + 2];
        for (size_t k = 0; k < 4; ++k) out += k <= n ? kDigits[(v >> (18 - 6 * k)) & 63] : '_';
    }
    return out;
}

AccountConnection::AccountConnection(std::unique_ptr<Stream> stream, const Game& game, Credentials credentials,
                                     bool create, Hooks hooks)
    : stream_(std::move(stream)),
      game_(game),
      credentials_(std::move(credentials)),
      create_(create),
      hooks_(std::move(hooks)) {
    std::transform(credentials_.email.begin(), credentials_.email.end(), credentials_.email.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    static const char kLetters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
    for (int i = 0; i < 32; ++i) clientChallenge_ += kLetters[(hooks_.random ? hooks_.random() : uint32_t(i)) % 62];
}

void AccountConnection::fail(int code, std::string text) {
    if (state_ == State::Failed) return;
    state_ = State::Failed;
    errorCode_ = code;
    errorText_ = std::move(text);
    core::logWarning("online: account: " + std::to_string(code) + " " + errorText_);
    if (stream_) stream_->close();
}

void AccountConnection::update(float seconds) {
    if (state_ == State::Failed || !stream_) return;
    std::vector<uint8_t> bytes;
    stream_->receive(bytes);
    received_.append(bytes.begin(), bytes.end());
    for (size_t end; (end = received_.find("\\final\\")) != std::string::npos;) {
        const std::string message = received_.substr(0, end);
        received_.erase(0, end + 7);
        handle(message);
        if (state_ == State::Failed) return;
    }
    const Stream::State link = stream_->state();
    if (link == Stream::State::Open) everOpen_ = true;
    if (link == Stream::State::Closed) {
        if (everOpen_)
            fail(kServerClosed, "The server has closed the connection.");
        else
            fail(kSocketError, "There was an error connecting a socket.");
        return;
    }
    if (state_ != State::LoggedIn) {
        waited_ += seconds;
        if (waited_ > kGivesUp) fail(kTimedOut, "The server did not answer.");
    }
}

void AccountConnection::sendLogin() {
    state_ = State::LoggingIn;
    stream_->send("\\login\\\\challenge\\" + clientChallenge_ + "\\user\\" + user() + "\\response\\" +
                  loginHash(credentials_.password, user(), clientChallenge_, serverChallenge_) +
                  "\\firewall\\1\\port\\0\\productid\\0\\gamename\\" + game_.name + "\\namespaceid\\0\\id\\1\\final\\");
}

void AccountConnection::handle(const std::string& message) {
    const Fields f = parseFields(message);
    if (f.empty()) return;
    const std::string& kind = f[0].first;
    if (kind == "error") {
        fail(std::atoi(field(f, "err").c_str()), field(f, "errmsg"));
        return;
    }
    if (kind == "ka") return;  // the server's keep-alive: nothing to do
    if (kind == "lc" && f[0].second == "1" && state_ == State::Connecting) {
        serverChallenge_ = field(f, "challenge");
        if (create_) {
            stream_->send("\\newuser\\\\email\\" + credentials_.email + "\\nick\\" + credentials_.nick +
                          "\\passwordenc\\" + encodePassword(credentials_.password) + "\\productid\\0\\gamename\\" +
                          game_.name + "\\namespaceid\\0\\uniquenick\\\\id\\1\\final\\");
        } else {
            sendLogin();
        }
        return;
    }
    if (kind == "nur" && state_ == State::Connecting) {
        userId_ = uint32_t(std::strtoul(field(f, "userid").c_str(), nullptr, 10));
        profileId_ = uint32_t(std::strtoul(field(f, "profileid").c_str(), nullptr, 10));
        sendLogin();
        return;
    }
    if (kind == "lc" && f[0].second == "2" && state_ == State::LoggingIn) {
        if (field(f, "proof") != loginHash(credentials_.password, user(), serverChallenge_, clientChallenge_)) {
            fail(kBadProof, "Could not authenticate server.");
            return;
        }
        sessionKey_ = uint32_t(std::strtoul(field(f, "sesskey").c_str(), nullptr, 10));
        userId_ = uint32_t(std::strtoul(field(f, "userid").c_str(), nullptr, 10));
        profileId_ = uint32_t(std::strtoul(field(f, "profileid").c_str(), nullptr, 10));
        state_ = State::LoggedIn;
        core::logInfo("online: logged in as profile " + std::to_string(profileId_));
        // The games this player can be invited to: Juiced's product id.
        stream_->send("\\inviteto\\\\sesskey\\" + std::to_string(sessionKey_) + "\\products\\" +
                      std::to_string(kJuicedProduct) + "\\final\\");
        return;
    }
    if (state_ != State::LoggedIn) return;
    if (kind == "bm") {
        const int type = std::atoi(f[0].second.c_str());
        if (type == 102) {
            // A ping from another player: answered 103 through the server.
            stream_->send("\\bm\\103\\sesskey\\" + std::to_string(sessionKey_) + "\\t\\" + field(f, "f") +
                          "\\msg\\1\\final\\");
            return;
        }
        // Text messages (1) are dropped, as the original registers nothing for them.
        if (type == 2 || type == 100 || type == 101) {
            buddyMessages_.push_back(
                {type, uint32_t(std::strtoul(field(f, "f").c_str(), nullptr, 10)), field(f, "msg")});
        }
        return;
    }
    if (kind == "pi") {
        profileNames_.emplace_back(uint32_t(std::strtoul(field(f, "profileid").c_str(), nullptr, 10)),
                                   field(f, "nick"));
    }
}

void AccountConnection::askProfile(uint32_t profile) {
    if (state_ != State::LoggedIn) return;
    stream_->send("\\getprofile\\\\sesskey\\" + std::to_string(sessionKey_) + "\\profileid\\" +
                  std::to_string(profile) + "\\id\\" + std::to_string(nextOperation_++) + "\\final\\");
}

void AccountConnection::addBuddy(uint32_t profile) {
    if (state_ != State::LoggedIn) return;
    stream_->send("\\addbuddy\\\\sesskey\\" + std::to_string(sessionKey_) + "\\newprofileid\\" +
                  std::to_string(profile) + "\\reason\\\\final\\");
}

void AccountConnection::authorizeBuddy(uint32_t profile, const std::string& sig) {
    if (state_ != State::LoggedIn) return;
    stream_->send("\\authadd\\\\sesskey\\" + std::to_string(sessionKey_) + "\\fromprofileid\\" +
                  std::to_string(profile) + "\\sig\\" + sig + "\\final\\");
}

void AccountConnection::deleteBuddy(uint32_t profile) {
    if (state_ != State::LoggedIn) return;
    stream_->send("\\delbuddy\\\\sesskey\\" + std::to_string(sessionKey_) + "\\delprofileid\\" +
                  std::to_string(profile) + "\\final\\");
}

void AccountConnection::invite(uint32_t profile, const std::string& location) {
    if (state_ != State::LoggedIn) return;
    // The location's key is the protocol's as servers read it (the
    // original's own bytes for it are not read: docs/formats/online.md).
    stream_->send("\\pinvite\\\\sesskey\\" + std::to_string(sessionKey_) + "\\profileid\\" + std::to_string(profile) +
                  "\\productid\\" + std::to_string(kJuicedProduct) + "\\location\\" + location + "\\final\\");
}

void AccountConnection::setStatus(int status, const std::string& statusText, const std::string& location) {
    if (state_ != State::LoggedIn) return;
    // Cut to 255 bytes, a '\' made '/'.
    const auto clean = [](std::string s) {
        if (s.size() > 255) s.resize(255);
        std::replace(s.begin(), s.end(), '\\', '/');
        return s;
    };
    const std::string text = clean(statusText), where = clean(location);
    if (statusSent_ && status == lastStatus_ && text == lastStatusText_ && where == lastLocation_) return;
    statusSent_ = true;
    lastStatus_ = status;
    lastStatusText_ = text;
    lastLocation_ = where;
    stream_->send("\\status\\" + std::to_string(status) + "\\sesskey\\" + std::to_string(sessionKey_) +
                  "\\statstring\\" + text + "\\locstring\\" + where + "\\final\\");
}

void AccountConnection::logout() {
    if (state_ == State::LoggedIn) stream_->send("\\logout\\\\sesskey\\" + std::to_string(sessionKey_) + "\\final\\");
    if (stream_) stream_->close();
    state_ = State::Failed;
    errorCode_ = 0;
}

} // namespace net::online
