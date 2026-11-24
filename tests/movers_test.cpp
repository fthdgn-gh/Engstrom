// Tests for the track's moving objects (scene::SplinePath, scene::SplineMover):
// docs/formats/track.md, "Moving objects".

#include "scene/track/spline_movers.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

std::array<float, 9> knot(float x, float z, float inX, float inZ, float outX, float outZ) {
    return {x, 0, z, inX, 0, inZ, outX, 0, outZ};
}

core::Vec3 position(const scene::SplineMover& m, size_t rider) {
    const core::Mat4 p = m.placement(rider);
    return {p.m[3], p.m[7], p.m[11]};
}

float distance(core::Vec3 a, core::Vec3 b) {
    const core::Vec3 d = a - b;
    return std::sqrt(core::dot(d, d));
}

// A closed square of straight segments, 100 m a side (handles a third of
// the way along, so the parameter runs uniformly): knots at (0, 0),
// (0, 100 m), (100 m, 100 m), (100 m, 0).
const float kThird = 10000.0f / 3.0f;
const std::vector<std::array<float, 9>> kSquare = {
    knot(0, 0, kThird, 0, 0, kThird), knot(0, 10000, 0, 10000 - kThird, kThird, 10000),
    knot(10000, 10000, 10000 - kThird, 10000, 10000, 10000 - kThird), knot(10000, 0, 10000, kThird, 10000 - kThird, 0)};

scene::SplineMover::Settings fixedSpeed(float cmPerSecond, bool even = false) {
    scene::SplineMover::Settings s;
    s.speedMin = s.speedMax = cmPerSecond;
    s.evenSpacing = even;
    return s;
}

} // namespace

int main() {
    const scene::SplinePath square(kSquare, true);

    // The curve.
    {
        const core::Vec3 half = square.at(0.5f), wrap = square.at(4.5f);
        check(std::fabs(half.z - 5000.0f) < 1.0f && std::fabs(half.x) < 1.0f && std::fabs(wrap.z - half.z) < 1.0f,
              "curve: Bezier segments with a uniform parameter, closed curves wrap");
    }

    // A rider moves at its speed, every frame, round the corners.
    {
        scene::CrtRandom random;
        scene::SplineMover mover(square, fixedSpeed(1000.0f), {"blimp"}, random);  // 10 m/s
        check(std::fabs(mover.placement(0).m[10] + 1.0f) < 1e-3f, "a rider faces along the curve, its nose -z");
        float travelled = 0.0f, worstStep = 0.0f;
        core::Vec3 last = position(mover, 0);
        for (int i = 0; i < 60 * 25; ++i) {  // 25 s at 60 frames a second
            mover.update(1.0f / 60.0f);
            const core::Vec3 p = position(mover, 0);
            const float step = distance(p, last);
            worstStep = std::max(worstStep, std::fabs(step - 1000.0f / 60.0f));
            travelled += step;
            last = p;
        }
        std::printf("  rider at (%.0f, %.0f) after %.0f m\n", last.x, last.z, travelled / 100.0f);
        check(worstStep < 1e-2f, "constant speed: speed x dt every frame on a closed spline");
        check(std::fabs(travelled - 25000.0f) < 10.0f, "speed x time along its heading");
        check(last.x > 9500.0f && last.z < 6000.0f && last.z > 3000.0f, "follows the loop round its corners");

        // On past knot 0: a closed spline wraps.
        for (int i = 0; i < 60 * 17; ++i) mover.update(1.0f / 60.0f);  // 42 s in all: 420 m of a 400 m loop
        const core::Vec3 p = position(mover, 0);
        std::printf("  after 42 s at (%.0f, %.0f)\n", p.x, p.z);
        check(std::fabs(p.x) < 500.0f && p.z > 1000.0f && p.z < 6000.0f, "a closed spline wraps: round again");
    }

    // An open straight: the rider slows over the last 20 m and stops.
    {
        scene::CrtRandom random;
        const std::vector<std::array<float, 9>> line = {knot(0, 0, 0, 0, 0, kThird),
                                                        knot(0, 10000, 0, 10000 - kThird, 0, 10000)};
        scene::SplineMover train(scene::SplinePath(line, false), fixedSpeed(1000.0f), {"train"}, random);
        for (int i = 0; i < 60 * 30; ++i) train.update(1.0f / 60.0f);
        const float end = train.placement(0).m[11];
        for (int i = 0; i < 60; ++i) train.update(1.0f / 60.0f);
        std::printf("  train stopped at %.0f cm\n", end);
        check(end > 9000.0f && end <= 10000.0f && train.placement(0).m[11] == end,
              "an open spline's rider stops at its end, for good");
    }

    // Cable cars stay level.
    {
        scene::CrtRandom random;
        std::vector<std::array<float, 9>> hill = {knot(0, 0, 0, 0, 0, kThird),
                                                  knot(0, 10000, 0, 10000 - kThird, 0, 10000)};
        hill[1][1] = hill[1][4] = hill[1][7] = 5000.0f;  // the end 50 m up
        scene::SplineMover cable(scene::SplinePath(hill, false), fixedSpeed(1000.0f), {"cablecar01", "lift"}, random);
        for (int i = 0; i < 60; ++i) cable.update(1.0f / 60.0f);
        check(std::fabs(cable.placement(0).m[9]) < 1e-4f && std::fabs(cable.placement(1).m[9]) > 0.1f,
              "cablecar* never pitches, others do");
    }

    // Where riders start.
    {
        // Several riders without EVEN_SPACING: a speed draw each, then a
        // random knot each. rand() from seed 1 gives 41, 18467, 6334, 26500:
        // knots 6334 % 4 = 2 and 26500 % 4 = 0.
        scene::CrtRandom random;
        scene::SplineMover two(square, fixedSpeed(1000.0f), {"a", "b"}, random);
        check(distance(position(two, 0), {10000, 0, 10000}) < 1.0f && distance(position(two, 1), {0, 0, 0}) < 1.0f,
              "several riders: each at a random knot, drawn after the speeds");

        // EVEN_SPACING, marks on knots: 3 riders a quarter of 400 m apart.
        scene::SplineMover spread(square, fixedSpeed(1000.0f, true), {"a", "b", "c"}, random);
        check(distance(position(spread, 0), {0, 0, 0}) < 1.0f && distance(position(spread, 1), {0, 0, 10000}) < 1.0f &&
                  distance(position(spread, 2), {10000, 0, 10000}) < 1.0f,
              "EVEN_SPACING: the first at knot 0, the rest a share of the loop apart");

        // Marks between knots: 2 riders, the second's mark a third of the way
        // round (133 m, a third into side 2). It starts at the knot past the
        // mark (knot 2), moved on by the 67 m between them: two thirds into
        // side 3 (docs: as the game does).
        scene::SplineMover pair(square, fixedSpeed(1000.0f, true), {"a", "b"}, random);
        const core::Vec3 p = position(pair, 1);
        std::printf("  second rider of two at (%.0f, %.0f)\n", p.x, p.z);
        check(distance(p, {10000, 0, 10000.0f / 3.0f}) < 2.0f,
              "EVEN_SPACING: past the knot by the mark's distance to it");
    }

    std::printf("%s (%d failure(s))\n", failures ? "FAILED" : "passed", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
