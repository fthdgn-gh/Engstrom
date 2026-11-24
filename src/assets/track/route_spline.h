#pragma once

// Route splines (<track>_<world>.spl in the track archive): text, "Jet
// Spline File". The starting grid and the AI's racing lines. Format:
// docs/formats/track.md.

#include <map>
#include <string>
#include <vector>

namespace assets {

struct GridPoint {
    float position[3] = {};
    float heading = 0.0f;  // radians about the vertical axis; 0 faces +z, pi/2 faces +x
};

struct SplinePoint {
    float position[3] = {};
    float a = 1.0f, b = 1.0f;  // two more values per point, meaning open (always 1.0 so far)
};

struct RouteSpline {
    std::vector<GridPoint> grid;                              // starting positions, pole first
    std::map<std::string, std::vector<SplinePoint>> splines;  // FAST, ATTACK, CENTRE
    std::string routeType;                                    // ROUTETYPE, when present
    // ROUTETYPE POINT2POINT n: the racing line (a loop like every route's)
    // runs out to point n, the finish of a point-to-point race; -1 if none.
    int pointToPointFinish = -1;
};

RouteSpline parseRouteSpline(const std::string& text);

} // namespace assets
