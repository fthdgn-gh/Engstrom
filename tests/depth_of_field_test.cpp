// Tests for play::DepthOfField's planes (docs/formats/effects.md, "Depth of
// field"): with the game's 15 cm near plane, the steps sit at 3, 1.43, 0.556
// and 0.429 times the focus's depth, by alphas 63, 30, 30 and 102; a focus
// under 35 cm away puts the nearest plane in front of the near plane (no step).

#include "play/depth_of_field.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

bool near(float a, float b) {
    return std::fabs(a - b) < 0.002f * std::fabs(b);
}

} // namespace

int main() {
    play::DepthOfField::Step s[4];
    play::DepthOfField::steps(1000.0f, s);
    check(near(s[0].depth, 3000.0f) && s[0].alpha == 63 && !s[0].nearer, "behind: 3 x the focus, alpha 63");
    check(near(s[1].depth, 1000.0f * 15.0f / 10.5f) && s[1].alpha == 30 && !s[1].nearer,
          "behind: 1.43 x the focus, alpha 30");
    check(near(s[2].depth, 1000.0f * 15.0f / 27.0f) && s[2].alpha == 30 && s[2].nearer,
          "in front: 0.556 x the focus, alpha 30");
    check(near(s[3].depth, 1000.0f * 15.0f / 35.0f) && s[3].alpha == 102 && s[3].nearer,
          "in front: 0.429 x the focus, alpha 102");
    play::DepthOfField::steps(30.0f, s);
    check(s[3].depth == 0.0f && s[2].depth > 0.0f, "a focus 30 cm away (under 35): the nearest step gone");
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
