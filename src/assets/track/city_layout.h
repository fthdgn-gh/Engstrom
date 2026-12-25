#pragma once

// Where the tracks lie in the city, for free roam over all of it
// (config/city.toml; docs/port/free-roam.md, "The whole city").

#include "assets/track/district.h"
#include "core/math.h"

#include <array>
#include <string>
#include <vector>

namespace assets {

struct CityLayout {
    struct Place {
        std::string track;
        core::Mat4 place;  // its points to the city's
    };
    struct Street {  // one the city model has not
        std::string to;
        std::vector<std::array<float, 2>> points;  // x, z of the city's, cm
    };
    // An intersection: along here, x and z from the city's street to the
    // district's road, the one leads into the other. Nowhere else.
    using Way = std::array<std::array<float, 2>, 2>;
    std::vector<Place> districts;
    std::vector<Way> ways;
    std::vector<Street> streets;
    std::vector<std::string> backdrops;  // parts of layer names, lower case
    std::vector<std::string> ground;     // and of the layers that are the districts' ground
    float beyond = 1e9f;                 // cm from a district's roads: another's ground

    // The district a track lies in: its own, or the one it is joined to.
    // Null: none.
    const Place* find(const std::string& track) const;
    bool isBackdrop(const std::string& layer) const;
    bool isGround(const std::string& layer) const;
    // An object of the district, its middle at (x, z) on the track; `radius`:
    // of its ground, which counts from its edge.
    bool isBackdrop(const assets::District& district, float x, float z, float radius = 0) const;
};

// config/city.toml (the last layer that has one). Empty without it.
CityLayout readCityLayout();

} // namespace assets
