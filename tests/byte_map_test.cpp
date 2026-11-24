// Tests for assets::ByteMap on a hand-made 64 x 64 map: uniform quadrants,
// nested nodes and an 8 x 8 leaf block, and the sampler's mapping (z
// flipped, texel centres).

#include "assets/track/byte_map.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

template <typename T>
void put(std::vector<uint8_t>& out, T v) {
    uint8_t b[sizeof v];
    std::memcpy(b, &v, sizeof v);
    out.insert(out.end(), b, b + sizeof v);
}

bool near(float a, float b) {
    return std::fabs(a - b) < 1e-4f;
}

// One tile. Root (node 0): quadrant 0 code 2, quadrant 1 code 0, quadrant 2
// node 1, quadrant 3 code 1. Node 1 (32 across): quadrant 0 node 2. Node 2
// (16 across): quadrant 0 block 0, quadrant 1 code 3. Block 0: code 3 at
// (x 1, z 0). Bounds (0, 0) .. (64, 64): one unit a texel.
std::vector<uint8_t> sampleMap() {
    std::vector<uint8_t> d;
    put<int32_t>(d, 64);  // width
    put<int32_t>(d, 64);  // height
    put<int32_t>(d, 0);   // base
    put<int32_t>(d, 255);
    put<float>(d, 3.0f / 255.0f);  // divisor
    for (float v : {0.0f, 0.0f, 0.0f, 0.0f}) put(d, v);
    for (float v : {64.0f, 0.0f, 64.0f, 0.0f}) put(d, v);
    put<int32_t>(d, 3);     // nodes
    put<int32_t>(d, 1);     // blocks
    put<uint32_t>(d, 255);  // the tile's root: node 0
    for (uint16_t c : std::initializer_list<uint16_t>{2, 0, 256, 1}) put(d, c);
    for (uint16_t c : std::initializer_list<uint16_t>{257, 0, 0, 0}) put(d, c);
    for (uint16_t c : std::initializer_list<uint16_t>{255, 3, 0, 0}) put(d, c);
    for (int row = 0; row < 8; ++row) put<uint16_t>(d, row == 0 ? uint16_t(3 << 2) : uint16_t(0));
    return d;
}

} // namespace

int main() {
    const assets::ByteMap map(sampleMap(), "test.pqh");
    check(map.width() == 64 && map.height() == 64, "size");
    // Texel (i, j) is world x = i, z = 64 - j (row 0 at the top, max z).
    check(near(map.sample(10.0f, 54.0f), 2.0f / 3.0f), "uniform quadrant 0: 2/3");
    check(near(map.sample(40.0f, 54.0f), 0.0f), "uniform quadrant 1: 0");
    check(near(map.sample(40.0f, 10.0f), 1.0f / 3.0f), "uniform quadrant 3: 1/3");
    check(near(map.sample(1.0f, 32.2f), 1.0f), "leaf block texel (1, 0): 1");
    check(near(map.sample(0.2f, 32.2f), 0.0f), "leaf block texel (0, 0): 0");
    check(near(map.sample(9.0f, 32.2f), 1.0f), "nested quadrant code: 1");
    check(near(map.sample(-1000.0f, 1000.0f), 2.0f / 3.0f), "outside: the edge texel");
    bool threw = false;
    try {
        assets::ByteMap({1, 2, 3}, "short.pqh");
    } catch (const std::exception&) {
        threw = true;
    }
    check(threw, "a short file throws");
    return failures == 0 ? 0 : 1;
}
