#pragma once

// The game's random generator for effects and dents: a 17-word lagged
// generator, seeded by an LCG, its first draw thrown away. Draws are 0..1
// (23 bits). docs/formats/effects.md ("Sparks") and damage.md ("Dents").

#include <cstdint>
#include <cstring>

namespace core {

class FastRand {
public:
    explicit FastRand(uint32_t x) {
        for (uint32_t& s : state_) {
            x = 1u - x * 0x53a9b4fbu;
            s = x;
        }
        i_ = 0;
        j_ = 10;
        next();  // one draw discarded
    }
    float next() {
        const uint32_t a = rotl(state_[size_t(i_)], 9) + rotl(state_[size_t(j_)], 13);
        state_[size_t(i_)] = a;
        i_ = i_ == 0 ? 16 : i_ - 1;
        j_ = j_ == 0 ? 16 : j_ - 1;
        const uint32_t bits = (a >> 9) | 0x3f800000u;
        float f;
        std::memcpy(&f, &bits, sizeof f);
        return f - 1.0f;
    }

private:
    static uint32_t rotl(uint32_t v, int n) { return (v << n) | (v >> (32 - n)); }
    uint32_t state_[17];
    int i_, j_;
};

} // namespace core
