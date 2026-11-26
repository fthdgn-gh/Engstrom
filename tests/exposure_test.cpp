// Tests for play::Exposure's rule (docs/formats/effects.md, "Exposure"): E
// moves at most 0.02 a game frame, within 0.8..2, and settles where the
// exposed bright end (0.7 L98 + 0.3 Lmean) sits at 0.8.

#include "play/exposure.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

} // namespace

int main() {
    float gain = 1.0f, velocity = 0.0f;
    play::Exposure::step(0.6f, 0.27f, gain, velocity);
    check(std::fabs(gain - 1.02f) < 1e-5f, "a dark frame: up by the most a frame allows");
    for (int i = 0; i < 600; ++i) play::Exposure::step(0.6f, 0.27f, gain, velocity);
    check(std::fabs(gain - 0.8f / (0.7f * 0.6f + 0.3f * 0.27f)) < 0.01f, "it settles where 0.7 L98 + 0.3 Lmean is 0.8");
    for (int i = 0; i < 600; ++i) play::Exposure::step(0.05f, 0.02f, gain, velocity);
    check(gain == 2.0f && velocity <= 0.0f, "a black frame: held at 2");
    for (int i = 0; i < 600; ++i) play::Exposure::step(1.0f, 1.0f, gain, velocity);
    check(gain == 0.8f && velocity >= 0.0f, "a white frame: held at 0.8");

    std::printf("%s (%d failure(s))\n", failures ? "FAILED" : "passed", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
