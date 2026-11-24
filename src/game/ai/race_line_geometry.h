#pragma once

// Questions an opponent asks of the racing line it drives: where the car is
// against it, which way the line runs a given distance ahead, and how much
// it bends over the stretch the car will cover soon. Pure geometry on a
// game::ProgressLine; docs/formats/opponents.md, "The racing line as a
// curve", "Steering" and "Speed".

#include "core/math.h"
#include "game/race/race_progress.h"

namespace game {

// A place on a line: the step that ends at point `step + 1`, a fraction
// `along` of the way through it (as the race progress measures the car).
struct LinePlace {
    const ProgressLine* line = nullptr;
    int step = 0;
    float along = 0;

    // The car's place: the step before the point the progress heads for.
    static LinePlace of(const ProgressLine& line, const RaceProgress& progress);
};

// The line at a place, and a point's sideways distance from it (cm,
// positive to the line's right, horizontal).
struct LineOffset {
    core::Vec3 point;      // on the curve
    core::Vec3 direction;  // the curve's direction there (horizontal, unit)
    float offset = 0;
};
LineOffset offsetFrom(const LinePlace& place, core::Vec3 position);

// The line's direction `distance` cm ahead of a place. The walk measures the
// first step with the length of the step before it (docs: a kept quirk).
core::Vec3 directionAhead(const LinePlace& place, float distance);

// The bend measure B: how much the line turns over the distance covered at
// `velocity` in `horizon` seconds, nearer turning counting more. 0 straight,
// 1 sharply bending.
float bendMeasure(const LinePlace& place, core::Vec3 velocity, float horizon);

// A vector's horizontal direction (unit).
core::Vec3 horizontal(core::Vec3 v);

} // namespace game
