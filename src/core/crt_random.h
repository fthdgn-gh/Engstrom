#pragma once

// The game's rand(): the C runtime's linear congruential generator,
// seed = seed * 214013 + 2531011, value (seed >> 16) & 32767. The game draws
// its career, its track loads and its movers from it
// (docs/formats/career.md, "Random numbers").

#include <cstdint>

namespace core {

class CrtRandom {
public:
    static constexpr int kMax = 32767;

    explicit CrtRandom(uint32_t seed = 1) : seed_(seed) {}  // 1: the runtime's default seed

    // 0..32767.
    int next() {
        seed_ = seed_ * 214013u + 2531011u;
        return int((seed_ >> 16) & 0x7fff);
    }
    // next() / 32767: 0..1 with both ends possible, as the game divides.
    float unit() { return float(next()) * (1.0f / 32767.0f); }
    // next() % n (n > 0).
    int below(int n) { return next() % n; }

    // The same draws as a standard generator (for std::shuffle and the
    // part randomiser): 0..32767.
    using result_type = uint32_t;
    static constexpr result_type min() { return 0; }
    static constexpr result_type max() { return kMax; }
    result_type operator()() { return result_type(next()); }

    uint32_t seed() const { return seed_; }
    void setSeed(uint32_t seed) { seed_ = seed; }

private:
    uint32_t seed_;
};

} // namespace core
