// Tests for assets::parseTrackTextures on hand-made texture directories
// (.d8w, .shd): where each texture lies in its pool.

#include "assets/track/track_files.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

void put(std::vector<uint8_t>& out, uint32_t v) {
    uint8_t b[4];
    std::memcpy(b, &v, 4);
    out.insert(out.end(), b, b + 4);
}

// A directory: runs of (offset field, texture sizes).
std::vector<uint8_t> directory(const std::vector<std::pair<uint32_t, std::vector<uint32_t>>>& runs) {
    std::vector<uint8_t> d;
    uint32_t count = 0, total = 0;
    for (const auto& r : runs) {
        count += uint32_t(r.second.size());
        for (uint32_t s : r.second) total += s;
    }
    put(d, count);
    put(d, uint32_t(runs.size()));
    put(d, total);
    for (const auto& [field, sizes] : runs) {
        uint32_t size = 0;
        for (uint32_t s : sizes) size += s;
        put(d, field);
        put(d, size);
        put(d, uint32_t(sizes.size()));
        for (uint32_t s : sizes) {
            put(d, s);
            d.insert(d.end(), 44, 0);  // the .ddt header, not read here
        }
    }
    return d;
}

} // namespace

int main() {
    // A run's offset field is the gap after the previous run: here runs of
    // 1000, 256 and 512 bytes with gaps 0, 5632 and 11264, as in Speedway's
    // route directories.
    const auto t = assets::parseTrackTextures(directory({{0, {600, 400}}, {5632, {256}}, {11264, {256, 256}}}), "test");
    check(t.size() == 5, "every texture read");
    check(t[0].offset == 0 && t[1].offset == 600, "the first run from the start of the pool, back to back");
    check(t[2].offset == 1000 + 5632, "the second run after the first one's end plus its gap");
    check(t[3].offset == 1000 + 5632 + 256 + 11264 && t[4].offset == t[3].offset + 256,
          "the third after the second's end plus its gap");
    check(t[2].run == 1 && t[4].run == 2, "textures know their run");

    // A first run's gap places it anywhere (the shadow sets after the first
    // in the shared _shadowMaps.txb).
    const auto s = assets::parseTrackTextures(directory({{1919488, {512}}, {4019712, {512}}}), "test");
    check(s[0].offset == 1919488 && s[1].offset == 1919488 + 512 + 4019712, "a first run at its gap");

    std::printf("%s (%d failure(s))\n", failures ? "FAILED" : "passed", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
