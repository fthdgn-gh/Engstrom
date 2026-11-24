#pragma once

// A route's racing line (a .spl spline: FAST, ATTACK or CENTRE) as a
// polyline with distances, for measuring progress round a race and for
// following it: a smooth curve through the file's points, sampled every
// 5 m or closer. Units: centimetres, track space, as the spline.

#include "assets/track/route_spline.h"
#include "core/math.h"

#include <string>
#include <vector>

namespace game {

class RouteLine {
public:
    RouteLine() = default;
    // The named spline (falling back to FAST, then CENTRE, then any).
    // Every route's line is a loop: the end joins the start.
    RouteLine(const assets::RouteSpline& route, const std::string& spline);

    bool empty() const { return points_.size() < 2; }
    bool closed() const { return closed_; }
    float length() const { return length_; }
    float distanceOfPoint(int i) const;  // along the line to the file's point i

    // The point at `distance` along the line (wrapped on a circuit, clamped
    // otherwise), and the line's direction there (unit, horizontal).
    core::Vec3 pointAt(float distance) const;
    core::Vec3 directionAt(float distance) const;

    // Distance along the line of the point nearest to `p` (in plan view).
    // `hint`: a segment to search around (from the last call), or -1.
    // `heading` (horizontal, unit), if not zero: only where the line runs
    // within 60 degrees of it.
    float project(core::Vec3 p, int& hint, core::Vec3 heading = {}) const;

private:
    int segmentAt(float distance) const;
    float wrap(float distance) const;

    std::vector<core::Vec3> points_;  // the sampled curve
    std::vector<float> distances_;    // along the line at each point; one more on a circuit
    std::vector<int> knotIndex_;      // the file's point i is points_[knotIndex_[i]]
    float length_ = 0;
    bool closed_ = true;
};

// Follows a car's progress round a race: its distance along the line,
// counted continuously so laps add up (crossing the start adds a lap).
class RouteProgress {
public:
    // `heading`: the way the car faces, to tell apart stretches of the line
    // that pass close by (a grid beside a point-to-point line's loop back).
    void reset(const RouteLine& line, core::Vec3 position, core::Vec3 heading = {});
    void update(const RouteLine& line, core::Vec3 position);
    float distance() const { return distance_; }  // total, from the line's start (negative before it)
    float lineDistance() const { return lineDistance_; }

private:
    float distance_ = 0, lineDistance_ = 0;
    int hint_ = -1;
};

} // namespace game
