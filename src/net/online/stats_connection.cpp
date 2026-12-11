#include "net/online/stats_connection.h"

// docs/formats/online.md, "Stats".

#include "core/log.h"
#include "net/online/accounts.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

namespace net::online {

namespace {

constexpr char kFinal[] = "\\final\\";

// The value after `\key\` in a message, up to the next `\`.
std::string valueOf(const std::string& text, const std::string& key) {
    const std::string tag = "\\" + key + "\\";
    size_t at = text.find(tag);
    if (at == std::string::npos) return {};
    at += tag.size();
    return text.substr(at, text.find('\\', at) == std::string::npos ? std::string::npos : text.find('\\', at) - at);
}

} // namespace

std::string StatsConnection::xorText(const std::string& text) {
    static const char kKey[] = "GameSpy3D";
    std::string out = text;
    for (size_t i = 0; i < out.size(); ++i) out[i] = char(out[i] ^ kKey[i % 9]);
    return out;
}

uint32_t StatsConnection::challengeHash(const std::string& challenge) {
    uint32_t h = 0;
    for (const char c : challenge) h = uint32_t(int32_t(static_cast<signed char>(c))) - h * 0x63306ce7u;
    return h;
}

std::string StatsConnection::authMessage(const std::string& challenge, const Game& game) {
    char number[16];
    std::snprintf(number, sizeof number, "%d", int32_t(challengeHash(challenge)));
    return "\\auth\\\\gamename\\" + game.name + "\\response\\" + AccountConnection::md5Hex(number + game.secretKey) +
           "\\port\\0\\id\\1";
}

StatsConnection::StatsConnection(std::unique_ptr<Stream> stream, const Game& game, uint32_t firstGame)
    : stream_(std::move(stream)), game_(game), nextGame_(firstGame) {}

void StatsConnection::fail() {
    if (state_ == State::Failed) return;
    state_ = State::Failed;
    core::logWarning("online: the stats server's connection failed");
    if (stream_) stream_->close();
}

void StatsConnection::send(const std::string& text) {
    stream_->send(xorText(text) + kFinal);
}

void StatsConnection::update(float seconds) {
    if (state_ == State::Failed || !stream_) return;
    const Stream::State link = stream_->state();
    if (link == Stream::State::Closed) {
        fail();
        return;
    }
    if (state_ != State::Connected) {
        waited_ += seconds;
        if (waited_ > kGivesUp) {
            fail();
            return;
        }
    }
    if (link != Stream::State::Open) return;
    if (state_ == State::Connecting) state_ = State::Authenticating;
    std::vector<uint8_t> bytes;
    stream_->receive(bytes);
    received_.append(bytes.begin(), bytes.end());
    if (state_ != State::Authenticating) return;
    // One of the server's messages: up to its plain `\final\`; the
    // challenge also once 38 bytes have come (as the original reads it).
    const size_t end = received_.find(kFinal);
    if (end == std::string::npos && (challengeAnswered_ || received_.size() < 38)) return;
    const std::string text = xorText(received_.substr(0, end));
    received_.erase(0, end == std::string::npos ? received_.size() : end + 7);
    if (!challengeAnswered_) {
        const std::string challenge = valueOf(text, "challenge");
        if (challenge.empty()) {
            fail();
            return;
        }
        send(authMessage(challenge, game_));
        challengeAnswered_ = true;
        return;
    }
    const std::string key = valueOf(text, "sesskey");
    if (key.empty()) {
        fail();
        return;
    }
    connectionId_ = uint32_t(std::atol(key.c_str()));
    state_ = State::Connected;
    core::logInfo("online: the stats server's connection is up");
}

uint32_t StatsConnection::newGame() {
    const uint32_t game = nextGame_++;
    if (state_ == State::Connected) {
        send("\\newgame\\\\connid\\" + std::to_string(connectionId_) + "\\sesskey\\" + std::to_string(game));
    }
    return game;
}

void StatsConnection::sendResults(uint32_t game, const std::string& data) {
    if (state_ != State::Connected) return;
    std::string wire = data;
    for (char& c : wire) {
        if (c == '\\') c = '\x01';
    }
    send("\\updgame\\\\sesskey\\" + std::to_string(game) + "\\done\\1\\gamedata\\" + wire);
}

} // namespace net::online
