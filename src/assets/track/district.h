#pragma once

// A district as one place to drive: all its routes joined. The routes of a
// track share their ground and differ in their walls, so the district is
// that ground with the walls no route has a road behind.
// docs/port/free-roam.md.

#include "assets/track/route_spline.h"
#include "assets/track/track_collision.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace assets {

struct DistrictRoute {
    TrackCollision collision;
    RouteSpline spline;
};

// Whether a route is another one driven the other way ("campbell_R1_rev"):
// it goes nowhere the other does not.
bool isReverseRoute(const std::string& world);

// The track that is the same place as this one (config/joined-districts.toml);
// none: "".
std::string joinedTrack(const std::string& track);

class District {
public:
    // The first route is the one started on: its ground is the district's.
    explicit District(const std::vector<DistrictRoute>& routes);

    // The shared ground and the walls round everything open.
    const TrackCollision& collision() const { return collision_; }
    // Whether a car can stand there (cm): some route's walls let it.
    bool open(float x, float z) const { return cellIs(open_, x, z); }
    // Whether something there would stand in the way: open, and so is all
    // within about 1.5 m, so a barrier at the edge of the road does not count.
    bool inTheWay(float x, float z) const { return cellIs(inner_, x, z); }
    // The city's streets that lead through the district's scenery (free roam
    // over the whole city): the street's height at a place, none where no
    // street is. What stands in one is in the way too.
    using Streets = std::function<std::optional<float>(float x, float z)>;
    void setStreets(Streets streets) { streets_ = std::move(streets); }
    bool hasStreets() const { return bool(streets_); }
    // Whether something from `low` to `high` there would block the street.
    bool blocksStreet(float x, float z, float low, float high) const;
    // The routes' centre lines: a place on a road and the way along it.
    struct RoadPoint {
        std::array<float, 3> position{}, along{};  // cm; unit
    };
    const std::vector<RoadPoint>& roads() const { return roads_; }
    // The centre lines to draw (the maps'), one a route.
    using RoadLine = std::vector<std::array<float, 3>>;
    const std::vector<RoadLine>& roadLines() const { return roadLines_; }
    // How much is open, square metres; of the first route alone.
    float openArea() const { return openArea_; }
    float firstRouteArea() const { return firstRouteArea_; }
    // From the first route's lines, with the joined walls (square metres):
    // what is reached, and what of it is not open, 0 when the walls are whole.
    struct Reach {
        float area = 0, outside = 0;
        float gapX = 0, gapZ = 0;  // where it first gets out
    };
    Reach reach(const DistrictRoute& first) const;

private:
    using Cells = std::vector<uint8_t>;
    bool cellIs(const Cells& cells, float x, float z) const;
    int column(float x) const;
    int row(float z) const;
    size_t at(int column, int row) const { return size_t(row) * size_t(columns_) + size_t(column); }
    void markGround();
    // The cells a car reaches from the route's lines without crossing its walls.
    // `order`: them in the order met, the nearest to the lines first.
    Cells reached(const DistrictRoute& route, std::vector<size_t>* order = nullptr) const;
    // `cells` grown (or shrunk) by one cell each way.
    Cells grown(const Cells& cells) const;
    Cells shrunk(const Cells& cells) const;
    void addWalls(const std::vector<DistrictRoute>& routes);
    // Adds the parts of a wall that have open road before them and none behind.
    void addWall(const std::array<float, 3>& from, const std::array<float, 3>& to, const float normal[3],
                 uint8_t surface);

    Streets streets_;
    TrackCollision collision_;
    float minX_ = 0, minZ_ = 0;
    int columns_ = 0, rows_ = 0;
    Cells ground_, open_, inner_;  // a byte per square metre
    std::vector<RoadPoint> roads_;
    std::vector<RoadLine> roadLines_;
    void addRoads(const RouteSpline& spline);
    float openArea_ = 0, firstRouteArea_ = 0;
};

} // namespace assets
