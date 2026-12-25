#pragma once

// The city between the districts (docs/port/free-roam.md, "The whole
// city"): the city map's model at the tracks' own scale, cut away where a
// district has scenery of its own, its streets led through that scenery to
// the district's roads and sloped to meet them. What it makes is the
// collision of the whole city and the model's meshes as they are to be drawn.

#include "assets/track/city_layout.h"
#include "assets/track/district.h"
#include "core/game_files.h"
#include "core/math.h"
#include "gfx/device.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace scene {

// A raster of the city from above, in the city's own axes.
struct CityGrid {
    static constexpr float kCell = 250.0f;  // cm
    float minX = 0, minZ = 0;
    int columns = 0, rows = 0;

    int column(float x) const;
    int row(float z) const;
    bool holds(int c, int r) const { return c >= 0 && r >= 0 && c < columns && r < rows; }
    size_t at(int c, int r) const { return size_t(r) * size_t(columns) + size_t(c); }
    size_t size() const { return size_t(columns) * size_t(rows); }
    // The cell of a place; none outside.
    std::optional<size_t> cell(float x, float z) const;
};

// The barriers across closed roads: what their vertices' uv.x picks, in a
// texture this many texels wide.
enum class BarrierColour { Concrete, White, Red, Post };
constexpr std::array<std::array<uint8_t, 3>, 4> kBarrierColours = {
    {{112, 110, 105}, {170, 170, 165}, {150, 22, 18}, {45, 45, 45}}};

class CityGround {
public:
    struct Part {
        std::string track;
        core::Mat4 place;  // its points to the city's
        const assets::District* district = nullptr;
    };
    // A piece of the model: one material's triangles in one place, small
    // enough to cull; its vertices in the start track's world.
    struct Mesh {
        std::string material;  // none: a barrier's, kBarrierColours
        std::vector<gfx::Vertex> vertices;
        std::vector<uint16_t> indices;
        core::Vec3 centre;
        float radius = 0;
    };

    // `parts`: the city's districts, the one started in first; its world is
    // the city's from then on. Throws std::runtime_error without the model.
    CityGround(const std::string& installDir, const assets::CityLayout& layout, const std::vector<Part>& parts);

    // From the city's points to the start track's world.
    const core::Mat4& toWorld() const { return toWorld_; }
    // A street of the city through a district's scenery, in that part's own
    // coordinates: its height, none where there is none.
    std::optional<float> street(size_t part, float x, float z) const;

    // All of it, in the start track's world.
    const assets::TrackCollision& collision() const { return collision_; }
    const std::vector<Mesh>& meshes() const { return meshes_; }
    std::vector<Mesh> takeMeshes() { return std::move(meshes_); }
    const std::vector<assets::District::RoadPoint>& roads() const { return roads_; }
    const std::vector<assets::District::RoadLine>& roadLines() const { return roadLines_; }

private:
    struct Corner {
        core::Vec3 at;  // the city's
        core::Vec3 normal;
        float uv[2];
        uint8_t colour[4];
    };
    struct Triangle {
        Corner corners[3];
        uint16_t material;
    };

    void readModel(core::GameFiles& files);
    void addStreets(const assets::CityLayout& layout);
    void raiseOverBumps();
    // How high an added street runs, by its points' places and how far along
    // it they are: from the ground at its start to the district's road at its
    // end, no steeper than it need be.
    std::vector<float> streetProfile(size_t count, const std::function<core::Vec3(size_t)>& place,
                                     const std::function<float(size_t)>& along) const;
    void size(const std::vector<Part>& parts);
    void markDistricts(core::GameFiles& files, const assets::CityLayout& layout);
    void followScenery(const std::vector<assets::CityLayout::Way>& ways);
    // A barrier across every road that ends: a street of the city's at a
    // district it does not lead into, a district's own that no race drives.
    void closeRoads();
    void addBarrier(const core::Vec3& a, const core::Vec3& b);
    void spreadHeights();
    // Where the city's streets are drawn, by cell.
    std::vector<uint8_t> shownStreets() const;
    void layGround();
    void placeBuildings();
    void addDistrictCollision();
    void addOutline();
    void addWall(const core::Vec3& a, const core::Vec3& b, core::Vec3 inwards, uint8_t surface);
    void addRoads();
    void makeMeshes();

    // The height of a district's own ground; none off it.
    std::optional<float> districtHeight(float x, float z) const;
    float lift(float x, float z) const;  // how far the model is raised there
    // Land laid at a district's rim: seen through its gaps, not driven on.
    bool underScenery(const Triangle& t, bool street) const;
    bool drivable(float x, float z, float height) const;
    uint8_t surfaceFor(const assets::CollisionSurface& surface);

    std::vector<Part> parts_;
    core::Mat4 toWorld_ = core::Mat4::identity();
    CityGrid grid_;
    std::vector<std::string> materials_;
    std::vector<Triangle> streets_, land_, buildings_;
    size_t cityStreets_ = 0;  // so many of streets_ are the model's, the rest added
    // By cell.
    // kOpen: a district's road; kCovered: it has scenery there; kNear: raised
    // to meet one; kFollowed: a street through its scenery; kAdded: a street of
    // config/city.toml's, which goes before the scenery; kRim: the edge of
    // what is kCovered, with the model's land just under it.
    enum : uint8_t { kOpen = 1, kCovered = 2, kNear = 4, kFollowed = 8, kAdded = 16, kRim = 32 };
    std::vector<uint8_t> marks_;
    std::vector<float> street_;   // the streets' height, the model's; kNone
    std::vector<uint8_t> paved_;  // a district draws a road there
    std::vector<float> lift_;
    // The kAdded streets' cells: how high they are to run, and the land there.
    std::unordered_map<uint32_t, std::pair<float, float>> added_;
    std::unordered_map<uint32_t, float> raised_;       // so much over what they were first given
    std::vector<float> ground_;                        // what can be driven on; kNone
    std::vector<float> model_;                         // the model's height, land or street; kNone
    std::vector<float> low_;                           // the lowest ground of the districts' scenery; kNone
    std::vector<std::pair<uint32_t, float>> scenery_;  // cells in streets: heights a district has there
    std::vector<Triangle> laid_;                       // streets and land as drawn and driven on
    std::vector<uint8_t> laidStreet_;  // 0 land, 1 a street, 2 one not drawn: a district's road is there

    assets::TrackCollision collision_;
    std::vector<Mesh> meshes_;
    std::vector<assets::District::RoadPoint> roads_;
    std::vector<assets::District::RoadLine> roadLines_;
};

} // namespace scene
