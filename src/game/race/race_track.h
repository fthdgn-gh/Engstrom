#pragma once

// Finds and loads what a race needs from a track: race files name a route
// by its world ("Engstrom_r1" for Engstrom_R1.wld in tracks/Engstrom
// District.dat). The racing lines and the collision, no graphics.

#include "assets/track/city_layout.h"
#include "assets/track/district.h"
#include "assets/track/route_spline.h"
#include "assets/track/track_collision.h"

#include <optional>
#include <string>
#include <vector>

namespace game {

struct RouteLocation {
    std::string track;  // folder / archive name, e.g. "Engstrom District"
    int route = 0;      // index in the track's .tdf
    std::string world;  // as the .tdf spells it, e.g. "Engstrom_R1.wld"
};

// A track's routes in its .tdf's order: their worlds without .wld. `track`
// is an archive's name in tracks/ (any case); none when it is missing.
std::vector<std::string> trackRoutes(const std::string& installDir, const std::string& track);

// The route whose world is `location` (+ ".wld"), any case.
std::optional<RouteLocation> findRoute(const std::string& installDir, const std::string& location);

struct RaceTrack {
    RouteLocation location;
    assets::RouteSpline route;
    assets::TrackCollision collision;
};

// Throws std::runtime_error when the route or its files are missing.
RaceTrack loadRaceTrack(const std::string& installDir, const std::string& location);

// The track's routes joined into one place to drive, on `route`'s ground (free
// roam). Throws std::runtime_error when the track or that route is missing.
// `reach`: checks the joined walls as well.
assets::District loadDistrict(const std::string& installDir, const std::string& track, size_t route,
                              assets::District::Reach* reach = nullptr);

// The city's districts for free roam over all of it, `track` first (started on
// `route`), the others from their Show Off routes. None when `track` has no
// place in it. Throws std::runtime_error when files are missing.
struct CityDistrict {
    std::string track;
    size_t route = 0;
    assets::District district;
};
std::vector<CityDistrict> loadCityDistricts(const std::string& installDir, const assets::CityLayout& layout,
                                            const std::string& track, size_t route);

// A route's file name in its track archive: "<track>_<world>.<ext>", lower case.
std::string routeFileName(const RouteLocation& location, const std::string& extension);

} // namespace game
