#include "assets/audio/engine_sound_tables.h"

#include "core/byte_reader.h"

#include <algorithm>
#include <cstdint>

namespace assets {

float EngineCurve::at(float v) const {
    v = std::clamp(v, x[0], x[3]);
    for (int k = 0; k < 3; ++k) {
        if (v <= x[k + 1]) {
            if (x[k] == x[k + 1]) return value[k];
            return value[k] + (value[k + 1] - value[k]) * (v - x[k]) / (x[k + 1] - x[k]);
        }
    }
    return value[3];
}

EngineSoundTables parseEngineSoundTables(const std::vector<uint8_t>& rev, const std::vector<uint8_t>& vol,
                                         const std::string& name) {
    // .rev: three blocks of N {low, high, recorded rpm}; .vol: three blocks
    // of N rows {four values, four x}.
    constexpr size_t kRevRow = 12, kVolRow = 32;
    core::ByteReader rr(rev, name + ".rev"), vr(vol, name + ".vol");
    if (rev.empty() || rev.size() % (3 * kRevRow) != 0) rr.fail("not three blocks of rows");
    const size_t n = rev.size() / (3 * kRevRow);
    if (vol.size() != n * 3 * kVolRow) vr.fail("does not match the .rev's " + std::to_string(n) + " bands");
    EngineSoundTables t;
    t.bands = int(n);
    for (int b = 0; b < 3; ++b) {
        for (size_t i = 0; i < n; ++i) {
            EngineRev r;
            r.low = rr.f32();
            r.high = rr.f32();
            r.recordedRpm = rr.f32();
            t.rev[size_t(b)].push_back(r);
            EngineCurve c;
            for (float& v : c.value) v = vr.f32();
            for (float& x : c.x) x = vr.f32();
            t.vol[size_t(b)].push_back(c);
        }
    }
    return t;
}

} // namespace assets
