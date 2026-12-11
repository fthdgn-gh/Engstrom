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

void GoaCipher::mix(const std::string& secretKey, uint8_t c[8], const std::vector<uint8_t>& salt) {
    if (secretKey.empty()) return;
    for (size_t i = 0; i < salt.size(); ++i) {
        const int k = int(static_cast<signed char>(secretKey[i % secretKey.size()]));
        const int at = (k * int(i)) % 8;  // C's remainder: the key's characters keep it positive
        c[(at + 8) % 8] ^= uint8_t(c[i & 7] ^ salt[i]);
    }
}

GoaCipher::GoaCipher(const std::string& secretKey, const uint8_t challenge[8], const std::vector<uint8_t>& salt) {
    uint8_t key[8];
    std::copy(challenge, challenge + 8, key);
    mix(secretKey, key, salt);
    schedule(key);
}

GoaCipher::GoaCipher(const uint8_t key[8]) {
    schedule(key);
}

uint8_t GoaCipher::keyed(uint8_t limit, const uint8_t key[8], size_t& at, uint8_t& sum) {
    if (limit == 0) return 0;
    unsigned mask = 1;
    while (mask < limit) mask = 2 * mask + 1;
    unsigned u = 0;
    int tries = 0;
    do {
        sum = uint8_t(s_[sum] + key[at++]);
        if (at >= 8) {
            at = 0;
            sum = uint8_t(sum + 8);
        }
        u = sum & mask;
        if (++tries > 11) u %= limit;
    } while (u > limit);
    return uint8_t(u);
}

void GoaCipher::schedule(const uint8_t key[8]) {
    for (int i = 0; i < 256; ++i) s_[i] = uint8_t(i);
    size_t at = 0;
    uint8_t sum = 0;
    for (int i = 255; i >= 0; --i) std::swap(s_[i], s_[keyed(uint8_t(i), key, at, sum)]);
    a_ = s_[1];
    r_ = s_[3];
    p_ = s_[5];
    q_ = s_[7];
    v_ = s_[sum];
}

// The byte the next one is XORed with (it does not depend on that byte).
uint8_t GoaCipher::stream() {
    r_ = uint8_t(r_ + s_[a_]);
    ++a_;
    const uint8_t t = s_[v_];
    s_[v_] = s_[r_];
    s_[r_] = s_[q_];
    s_[q_] = s_[a_];
    s_[a_] = t;
    p_ = uint8_t(p_ + s_[t]);
    return uint8_t(s_[s_[uint8_t(s_[q_] + s_[r_] + s_[v_])]] ^ s_[uint8_t(s_[p_] + s_[a_])]);
}

void GoaCipher::decrypt(uint8_t* data, size_t size) {
    for (size_t i = 0; i < size; ++i) {
        const uint8_t c = data[i];
        data[i] = uint8_t(stream() ^ c);
        q_ = data[i];
        v_ = c;
    }
}

void GoaCipher::encrypt(uint8_t* data, size_t size) {
    for (size_t i = 0; i < size; ++i) {
        const uint8_t m = data[i];
        data[i] = uint8_t(stream() ^ m);
        q_ = m;
        v_ = data[i];
    }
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
