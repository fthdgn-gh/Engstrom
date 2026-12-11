#include "net/online/gamespy.h"

#include <cctype>
#include <utility>

namespace net::online {

Servers Servers::forDomain(const Game& game, const std::string& domain) {
    Servers s;
    s.available = game.name + ".available." + domain;
    s.master = game.name + ".master." + domain;
    s.list = game.name + ".ms" + std::to_string(stringHash(game.name) % 20) + "." + domain;
    s.natneg1 = "natneg1." + domain;
    s.natneg2 = "natneg2." + domain;
    s.accounts = "gpcm." + domain;
    s.search = "gpsp." + domain;
    s.stats = game.name + ".gamestats." + domain;
    s.leaderboards = "gamestats." + domain;
    return s;
}

uint32_t stringHash(const std::string& text) {
    uint32_t h = 0;
    for (const unsigned char c : text) h = uint32_t(std::tolower(c)) - h * 0x63306ce7u;
    return h;
}

std::string challengeAnswer(const std::string& secretKey, const std::string& challenge) {
    uint8_t s[256];
    for (int i = 0; i < 256; ++i) s[i] = uint8_t(i);
    if (!secretKey.empty()) {
        uint8_t j = 0;
        for (size_t i = 0, k = 0; i < 256; ++i, k = (k + 1) % secretKey.size()) {
            j = uint8_t(j + s[i] + uint8_t(secretKey[k]));
            std::swap(s[i], s[j]);
        }
    }
    std::vector<uint8_t> out;
    out.reserve(challenge.size());
    uint8_t i = 0, j = 0;
    for (const char c : challenge) {
        const uint8_t b = uint8_t(c);
        i = uint8_t(i + b + 1);  // the plain byte moves the index too
        j = uint8_t(j + s[i]);
        std::swap(s[i], s[j]);
        out.push_back(uint8_t(b ^ s[uint8_t(s[i] + s[j])]));
    }
    return base64NoPad(out);
}

std::string base64NoPad(const std::vector<uint8_t>& bytes) {
    static const char kDigits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    for (size_t i = 0; i < bytes.size(); i += 3) {
        const uint32_t a = bytes[i];
        const uint32_t b = i + 1 < bytes.size() ? bytes[i + 1] : 0;
        const uint32_t c = i + 2 < bytes.size() ? bytes[i + 2] : 0;
        const uint32_t v = (a << 16) | (b << 8) | c;
        for (int shift = 18; shift >= 0; shift -= 6) out += kDigits[(v >> shift) & 63];
    }
    return out;
}

} // namespace net::online
