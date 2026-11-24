#pragma once

// A car's engine sound tables (audio/cars/<car>/<car>.rev and .vol): raw
// little-endian floats in three blocks of N rows, N the engine bank's
// bands (idle, then low/mid/high or low/high).
// Format and meaning: docs/formats/audio-banks.md, "Engine sound tables".

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace assets {

struct EngineRev {
    float low = 0, high = 0;  // the rpm range the band sounds in
    float recordedRpm = 0;    // the rpm its sample was recorded at
};

// A curve of four points (x rising), linear between them.
struct EngineCurve {
    float value[4] = {};
    float x[4] = {};
    // The game's curve lookup: x clamped to the curve's
    // range; on a step (two equal x) the left value.
    float at(float at) const;
};

struct EngineSoundTables {
    int bands = 0;  // N
    // Block 0: per band, its range and recorded rpm (.rev) and its volume
    // over rpm (.vol). Block 1: the same for the throttle-off set (read by
    // the game but never used). Block 2: rows 0 and 1 the off and on gains
    // over throttle x 10000, row 2's first value the transmission whine's
    // gain (0: 0.64).
    std::array<std::vector<EngineRev>, 3> rev;
    std::array<std::vector<EngineCurve>, 3> vol;
};

// Throws core::ParseError when the sizes do not fit three blocks of the
// same N rows.
EngineSoundTables parseEngineSoundTables(const std::vector<uint8_t>& rev, const std::vector<uint8_t>& vol,
                                         const std::string& name);

} // namespace assets
