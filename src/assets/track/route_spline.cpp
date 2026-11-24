#include "assets/track/route_spline.h"

#include <cstdlib>
#include <sstream>

namespace assets {

namespace {

// "1.0f" is written with a C suffix in the files; strtof stops before it.
float number(const std::string& s) {
    return std::strtof(s.c_str(), nullptr);
}

} // namespace

RouteSpline parseRouteSpline(const std::string& text) {
    RouteSpline route;
    std::istringstream lines(text);
    std::vector<SplinePoint>* current = nullptr;
    for (std::string line; std::getline(lines, line);) {
        std::istringstream in(line);
        std::vector<std::string> w;
        for (std::string word; in >> word;) w.push_back(word);
        if (w.empty() || w[0][0] == ';') continue;
        if (w[0] == "GRIDPOINT" && w.size() >= 5) {
            GridPoint g;
            for (int i = 0; i < 3; ++i) g.position[i] = number(w[size_t(i) + 1]);
            g.heading = number(w[4]);
            route.grid.push_back(g);
        } else if (w[0] == "BEGINSPLINE" && w.size() >= 2) {
            current = &route.splines[w[1]];
        } else if (w[0] == "ENDSPLINE") {
            current = nullptr;
        } else if (w[0] == "POINT" && current && w.size() >= 4) {
            SplinePoint p;
            for (int i = 0; i < 3; ++i) p.position[i] = number(w[size_t(i) + 1]);
            if (w.size() >= 6) {
                p.a = number(w[4]);
                p.b = number(w[5]);
            }
            current->push_back(p);
        } else if (w[0] == "ROUTETYPE" && w.size() >= 2) {
            route.routeType = w[1];
            for (size_t i = 2; i < w.size(); ++i) route.routeType += " " + w[i];
            if (w[1] == "POINT2POINT" && w.size() >= 3) route.pointToPointFinish = std::atoi(w[2].c_str());
        }
    }
    return route;
}

} // namespace assets
