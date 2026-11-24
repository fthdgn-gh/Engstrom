#include "game/ai/race_line_geometry.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace game {

namespace {

constexpr int kBendSamples = 10;   // a tenth of the distance a sample; at most this many steps
constexpr float kBendFull = 3.0f;  // summed angle (rad) that makes B = 1

} // namespace

core::Vec3 horizontal(core::Vec3 v) {
    return core::normalize({v.x, 0.0f, v.z});
}

LinePlace LinePlace::of(const ProgressLine& line, const RaceProgress& progress) {
    return {&line, line.wrap(progress.next() - 1), progress.along()};
}

LineOffset offsetFrom(const LinePlace& place, core::Vec3 position) {
    LineOffset o;
    o.point = place.line->curvePoint(place.step, place.along);
    o.direction = place.line->curveDirection(place.step, place.along);
    o.offset = (position.x - o.point.x) * o.direction.z - (position.z - o.point.z) * o.direction.x;
    return o;
}

core::Vec3 directionAhead(const LinePlace& place, float distance) {
    const ProgressLine& line = *place.line;
    const std::vector<ProgressLine::Point>& points = line.points();
    int i = place.step;
    float walked = (1.0f - place.along) * points[size_t(i)].length;
    float t = 1.0f - (walked - distance) / points[size_t(i)].length;
    while (walked < distance) {
        i = line.wrap(i + 1);
        t = (distance - walked) / points[size_t(i)].length;
        walked += points[size_t(i)].length;
    }
    return line.curveDirection(i, t);
}

float bendMeasure(const LinePlace& place, core::Vec3 velocity, float horizon) {
    // Sample the curve's direction every tenth of the distance (at least a
    // tenth of a step, at most a whole one) and add up how far each turns
    // from the one before, the first against where the car is going.
    const ProgressLine& line = *place.line;
    const std::vector<ProgressLine::Point>& points = line.points();
    const float reach = std::sqrt(core::dot(velocity, velocity)) * horizon * 100.0f;  // cm
    core::Vec3 before = horizontal(velocity);
    float sum = 0.0f, covered = 0.0f;
    if (reach > 0.0f) {
        int i = place.step;
        float t = place.along;
        int steps = 0;
        do {
            const float stride = std::clamp(reach / float(kBendSamples) / points[size_t(i)].length, 0.1f, 1.0f);
            while (t < 1.0f) {
                const float near = covered / reach;
                const core::Vec3 dir = line.curveDirection(i, t);
                sum += (1.0f - near * near) * std::acos(std::clamp(core::dot(before, dir), -1.0f, 1.0f));
                covered += stride * points[size_t(i)].length;
                if (covered > reach) break;
                t += stride;
                before = dir;
            }
            t -= 1.0f;
            i = line.wrap(i + 1);
        } while ((!line.pointToPoint() || i <= line.finish()) && ++steps <= kBendSamples && covered < reach);
    }
    return std::sqrt(std::clamp(sum, 0.0f, kBendFull) / kBendFull);
}

} // namespace game
