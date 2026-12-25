#include "scene/city/city_ground.h"

#include "assets/car/boh_model.h"
#include "assets/graphics/d8m_mesh.h"
#include "assets/track/track_files.h"
#include "core/log.h"
#include "core/text.h"
#include "scene/gpu_upload.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <map>
#include <numeric>
#include <stdexcept>
#include <tuple>
#include <unordered_map>
#include <utility>

namespace scene {

namespace {

constexpr float kNone = -1e30f;
constexpr float kStep = 120.0f;   // a street follows ground that rises less than this a cell, cm
constexpr float kLevel = 250.0f;  // ground this much higher or lower is another level
constexpr float kSlope = 0.07f;   // how steeply the model rises to meet a district
constexpr float kReachMin = 6000.0f, kReachMax = 30000.0f;  // ... over how far, cm
constexpr float kEdge = 1500.0f;                            // the land rises or sinks to a district's edge by no more
constexpr uint32_t kTarmac = 0x0b;  // the tracks' road material (docs/formats/material-programs.md)
constexpr float kFine = 700.0f;     // the longest side of a triangle there
constexpr float kCoarse = 5000.0f;  // ... and at the edge of what can be driven on
constexpr float kChunk = 40000.0f;  // a mesh's extent
constexpr float kBarrierMin = 1000.0f, kBarrierMax = 6000.0f;  // how wide a closed road may be
constexpr float kBarrierBack = 150.0f;                         // from the last cell a car reaches
constexpr float kBlock = 300.0f;                               // of a barrier
constexpr float kBumpSlope = 25.0f;                            // up to there, a cell
constexpr float kBump = 300.0f;                                // a district's ground may stick out of an added street
constexpr float kWayWidth = 5000.0f;                           // of an intersection, the street and its corners
constexpr float kStreetWidth = 3000.0f;
constexpr float kScenery = 100000.0f;  // an object of a larger radius than this is no ground to go by

struct Point2 {
    float x, z;
};

// Calls `cell(index, height)` for the cells whose middles lie on the triangle.
template <class Cell>
void raster(const CityGrid& g, const core::Vec3& a, const core::Vec3& b, const core::Vec3& c, Cell&& cell) {
    const float area = (b.x - a.x) * (c.z - a.z) - (c.x - a.x) * (b.z - a.z);
    if (std::fabs(area) < 1.0f) return;
    const int c0 = std::max(0, g.column(std::min({a.x, b.x, c.x}))),
              c1 = std::min(g.columns - 1, g.column(std::max({a.x, b.x, c.x}))),
              r0 = std::max(0, g.row(std::min({a.z, b.z, c.z}))),
              r1 = std::min(g.rows - 1, g.row(std::max({a.z, b.z, c.z})));
    // A little past its sides, so that seams close.
    const float reach = std::max(
        {std::hypot(b.x - a.x, b.z - a.z), std::hypot(c.x - b.x, c.z - b.z), std::hypot(a.x - c.x, a.z - c.z)});
    const float slack = 0.5f * CityGrid::kCell * reach / std::fabs(area);
    for (int r = r0; r <= r1; ++r) {
        const float z = g.minZ + (float(r) + 0.5f) * CityGrid::kCell;
        for (int col = c0; col <= c1; ++col) {
            const float x = g.minX + (float(col) + 0.5f) * CityGrid::kCell;
            const float v = ((x - a.x) * (c.z - a.z) - (c.x - a.x) * (z - a.z)) / area;
            const float w = ((b.x - a.x) * (z - a.z) - (x - a.x) * (b.z - a.z)) / area;
            if (v < -slack || w < -slack || v + w > 1.0f + slack) continue;
            const float y = a.y + (b.y - a.y) * std::clamp(v, 0.0f, 1.0f) + (c.y - a.y) * std::clamp(w, 0.0f, 1.0f);
            cell(g.at(col, r), y);
        }
    }
}

core::Vec3 faceNormal(const core::Vec3& a, const core::Vec3& b, const core::Vec3& c) {
    const core::Vec3 n = core::cross(b - a, c - a);
    const float length = std::sqrt(core::dot(n, n));
    return length > 1e-3f ? n * (1.0f / length) : core::Vec3{0, 0, 0};
}

core::Vec3 turned(const core::Mat4& m, const core::Vec3& v) {
    return m.transformPoint(v) - m.transformPoint({0, 0, 0});
}

std::array<int, 3> whole(const core::Vec3& v) {
    return {int(std::lround(v.x)), int(std::lround(v.y)), int(std::lround(v.z))};
}

bool contains(const std::string& text, const char* part) {
    return text.find(part) != std::string::npos;
}

// Nothing to drive on: the sea, the river, the harbour and its walls.
bool isWater(const std::string& name) {
    const std::string material = core::toLower(name);
    return contains(material, "river") || contains(material, "rver") || contains(material, "harbour") ||
           contains(material, "_sea");
}

} // namespace

int CityGrid::column(float x) const {
    return int(std::floor((x - minX) / kCell));
}

int CityGrid::row(float z) const {
    return int(std::floor((z - minZ) / kCell));
}

std::optional<size_t> CityGrid::cell(float x, float z) const {
    const int c = column(x), r = row(z);
    return holds(c, r) ? std::optional<size_t>(at(c, r)) : std::nullopt;
}

CityGround::CityGround(const std::string& installDir, const assets::CityLayout& layout, const std::vector<Part>& parts)
    : parts_(parts) {
    toWorld_ = core::affineInverse(parts_.at(0).place);
    core::GameFiles files(installDir);
    for (const char* archive : {"mesh.dat", "models.dat"}) files.mount(archive);
    size(parts_);
    readModel(files);
    markDistricts(files, layout);
    addStreets(layout);
    raiseOverBumps();
    followScenery(layout.ways);
    spreadHeights();
    layGround();
    addDistrictCollision();
    addOutline();
    placeBuildings();
    addRoads();
    makeMeshes();
    closeRoads();
    size_t cells = 0;
    for (const float y : ground_) cells += y != kNone;
    core::logDiagnostic("city: " + std::to_string(int(float(cells) * 6.25f)) + " m2 to drive on, " +
                        std::to_string(collision_.triangles.size()) + " triangles, " +
                        std::to_string(collision_.edges.size() / 2) + " walls, " + std::to_string(meshes_.size()) +
                        " meshes");
    laid_.clear();
    buildings_.clear();
}

void CityGround::size(const std::vector<Part>& parts) {
    core::Vec3 low{1e30f, 0, 1e30f}, high{-1e30f, 0, -1e30f};
    for (const Part& p : parts) {
        for (const auto& v : p.district->collision().vertices) {
            const core::Vec3 q = p.place.transformPoint({v[0], v[1], v[2]});
            low = {std::min(low.x, q.x), 0, std::min(low.z, q.z)};
            high = {std::max(high.x, q.x), 0, std::max(high.z, q.z)};
        }
    }
    const float rim = 40000.0f;
    grid_.minX = low.x - rim;
    grid_.minZ = low.z - rim;
    grid_.columns = grid_.column(high.x + rim) + 1;
    grid_.rows = grid_.row(high.z + rim) + 1;
    marks_.assign(grid_.size(), 0);
    street_.assign(grid_.size(), kNone);
    lift_.assign(grid_.size(), 0.0f);
    ground_.assign(grid_.size(), kNone);
    low_.assign(grid_.size(), kNone);
}

void CityGround::readModel(core::GameFiles& files) {
    const auto boh = files.read("angel_city.boh");
    if (!boh) throw std::runtime_error("no city model");
    const std::function<void(const assets::BohNode&, const core::Mat4&)> add = [&](const assets::BohNode& node,
                                                                                   const core::Mat4& parent) {
        const core::Mat4 place = parent * core::Mat4::fromArray(node.matrix);
        const std::string name = core::toLower(node.name);
        // (The root's own mesh is a placeholder.)
        const bool wanted =
            node.type == assets::BohNode::Type::Mesh && !node.isAttachmentPoint() && !contains(name, "root");
        auto data = wanted ? files.read(node.mesh + ".d8m") : std::nullopt;
        if (wanted && !data) data = files.read("mesh\\" + node.mesh + ".d8m");
        if (data) {
            const assets::D8mMesh mesh = assets::parseD8m(*data, node.mesh);
            for (const assets::D8mGroup& g : mesh.groups) {
                const std::vector<uint16_t> indices = assets::triangleList(mesh, g);
                const std::vector<gfx::Vertex> vertices =
                    convertVertices(g.elements, g.stride, g.vertexCount, g.vertices.data());
                const std::string material = core::toLower(g.material);
                // The river stays the districts' own; the map's cliffs hold nothing up.
                const bool street = contains(material, "road");
                const bool land = !contains(name, "building");
                auto& list = street ? streets_ : land ? land_ : buildings_;
                const uint16_t id = uint16_t(materials_.size());
                materials_.push_back(g.material);
                for (size_t i = 0; i + 2 < indices.size(); i += 3) {
                    Triangle t{};
                    t.material = id;
                    for (size_t k = 0; k < 3; ++k) {
                        const gfx::Vertex& v = vertices[indices[i + k]];
                        t.corners[k].at = place.transformPoint({v.position[0], v.position[1], v.position[2]});
                        t.corners[k].normal = turned(place, {v.normal[0], v.normal[1], v.normal[2]});
                        std::copy(v.uv, v.uv + 2, t.corners[k].uv);
                        std::copy(v.colour, v.colour + 4, t.corners[k].colour);
                    }
                    list.push_back(t);
                }
            }
        }
        for (const assets::BohNode& child : node.children) add(child, place);
    };
    add(assets::parseBoh(*boh, "angel_city.boh"), core::Mat4::identity());
}

void CityGround::raiseOverBumps() {
    // Where a district's ground would stick out of an added street, the
    // street goes over it, and slopes up to there.
    std::vector<uint32_t> next;
    for (const auto& [cell, heights] : added_) {
        const float raise = low_[cell] == kNone ? 0.0f : low_[cell] + 15.0f - heights.first;
        if (!(marks_[cell] & kCovered) || raise <= 0.0f || raise > kBump) continue;
        raised_[cell] = raise;
        next.push_back(cell);
    }
    for (size_t n = 0; n < next.size(); ++n) {
        const float raise = raised_[next[n]] - kBumpSlope;
        if (raise <= 0.0f) continue;
        for (const int side : {-1, 1, -grid_.columns, grid_.columns}) {
            const uint32_t beside = uint32_t(int64_t(next[n]) + side);
            if (!added_.count(beside)) continue;
            float& there = raised_[beside];
            if (there >= raise) continue;
            there = raise;
            next.push_back(beside);
        }
    }
    for (const auto& [cell, raise] : raised_) {
        added_[cell].first += raise;
        street_[cell] += raise;
    }
}

void CityGround::addStreets(const assets::CityLayout& layout) {
    uint16_t material = 0;
    for (size_t i = 0; i < materials_.size(); ++i) {
        if (core::toLower(materials_[i]) == "ab_road") material = uint16_t(i);
    }
    cityStreets_ = streets_.size();
    // The model's land, and what is on top: it or a street.
    std::vector<float> land(grid_.size(), kNone);
    const auto cover = [&](const std::vector<Triangle>& list, std::vector<float>& heights) {
        for (const Triangle& t : list) {
            if (isWater(materials_[t.material])) continue;
            raster(grid_, t.corners[0].at, t.corners[1].at, t.corners[2].at,
                   [&](size_t cell, float y) { heights[cell] = std::max(heights[cell], y); });
        }
    };
    cover(land_, land);
    model_ = land;
    cover(streets_, model_);
    for (const assets::CityLayout::Street& street : layout.streets) {
        // A row of points across it every ten metres.
        struct Row {
            core::Vec3 middle, side;
            float along;
        };
        std::vector<Row> rows;
        float length = 0;
        for (size_t i = 0; i + 1 < street.points.size(); ++i) {
            const auto &p = street.points[i], &q = street.points[i + 1];
            const float x = q[0] - p[0], z = q[1] - p[1], part = std::hypot(x, z);
            const int count = std::max(1, int(part / 1000.0f));
            for (int k = i ? 1 : 0; k <= count; ++k) {
                const float t = float(k) / float(count);
                rows.push_back({{p[0] + x * t, 0, p[1] + z * t},
                                core::Vec3{-z, 0, x} * (0.5f * kStreetWidth / part),
                                length + part * t});
            }
            length += part;
        }
        if (rows.size() < 2) continue;
        const std::vector<float> height = streetProfile(
            rows.size(), [&](size_t i) { return rows[i].middle; }, [&](size_t i) { return rows[i].along; });
        const auto corner = [&](size_t row, int k) {
            Corner c{};
            c.at = rows[row].middle + rows[row].side * (k ? 1.0f : -1.0f);
            c.at.y = height[row];
            c.normal = {0, 1, 0};
            c.uv[0] = float(k);
            c.uv[1] = rows[row].along / kStreetWidth;
            std::fill(c.colour, c.colour + 4, uint8_t(255));
            return c;
        };
        for (size_t row = 0; row + 1 < rows.size(); ++row) {
            const Corner c[4] = {corner(row, 0), corner(row, 1), corner(row + 1, 0), corner(row + 1, 1)};
            for (const Triangle& t : {Triangle{{c[0], c[1], c[2]}, material}, Triangle{{c[2], c[1], c[3]}, material}}) {
                streets_.push_back(t);
                raster(grid_, t.corners[0].at, t.corners[1].at, t.corners[2].at, [&](size_t cell, float y) {
                    marks_[cell] |= kAdded;
                    street_[cell] = y;
                    // (Off the districts, the city's own street it runs along; there the land.)
                    const float base = marks_[cell] & kCovered && land[cell] != kNone ? land[cell] : model_[cell];
                    added_[uint32_t(cell)] = {y, base != kNone ? base : y};
                });
            }
        }
    }
}

std::vector<float> CityGround::streetProfile(size_t count, const std::function<core::Vec3(size_t)>& place,
                                             const std::function<float(size_t)>& along) const {
    // The ground under each point, and whether it is a district's, which the
    // street cannot cut into.
    std::vector<float> ground(count, 0.0f);
    std::vector<uint8_t> fixed(count, 0);
    for (size_t i = 0; i < count; ++i) {
        const core::Vec3 p = place(i);
        const auto cell = grid_.cell(p.x, p.z);
        if (!cell) continue;
        fixed[i] = low_[*cell] != kNone;
        ground[i] = fixed[i] ? low_[*cell] : model_[*cell] != kNone ? model_[*cell] : 0.0f;
    }
    const float first = ground.front() + 10.0f;  // on top of the street it leaves
    const core::Vec3 end = place(count - 1);
    const float last = districtHeight(end.x, end.z).value_or(ground.back());
    std::vector<float> height(count);
    for (float slope = kSlope; slope < 0.4f; slope += 0.02f) {
        for (size_t i = 0; i < count; ++i) {
            const float down = std::min(first + slope * along(i), last + slope * (along(count - 1) - along(i)));
            height[i] = std::min(ground[i], down);
            if (fixed[i] && i + 1 < count) height[i] = std::max(height[i], ground[i] + 5.0f);
        }
        height.front() = first, height.back() = last;
        for (size_t i = 1; i < count; ++i)
            height[i] = std::max(height[i], height[i - 1] - slope * (along(i) - along(i - 1)));
        for (size_t i = count - 1; i-- > 0;)
            height[i] = std::max(height[i], height[i + 1] - slope * (along(i + 1) - along(i)));
        if (height.front() < first + 30.0f && height.back() < last + 30.0f) break;
    }
    return height;
}

std::optional<float> CityGround::districtHeight(float x, float z) const {
    std::optional<float> height;
    for (const Part& part : parts_) {
        const core::Vec3 p = core::affineInverse(part.place).transformPoint({x, 0, z});
        if (!part.district->open(p.x, p.z)) continue;
        const assets::TrackCollision& ground = part.district->collision();
        for (const assets::CollisionTriangle& t : ground.triangles) {
            const auto &a = ground.vertices[t.vertices[0]], &b = ground.vertices[t.vertices[1]],
                       &c = ground.vertices[t.vertices[2]];
            const float area = (b[0] - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (b[2] - a[2]);
            if (std::fabs(area) < 1.0f) continue;
            const float v = ((p.x - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (p.z - a[2])) / area;
            const float w = ((b[0] - a[0]) * (p.z - a[2]) - (p.x - a[0]) * (b[2] - a[2])) / area;
            if (v < 0 || w < 0 || v + w > 1) continue;
            const float y = part.place.transformPoint({p.x, a[1] + (b[1] - a[1]) * v + (c[1] - a[1]) * w, p.z}).y;
            height = std::max(height.value_or(kNone), y);
        }
    }
    return height;
}

void CityGround::markDistricts(core::GameFiles& files, const assets::CityLayout& layout) {
    for (const Triangle& t : streets_) {
        raster(grid_, t.corners[0].at, t.corners[1].at, t.corners[2].at,
               [&](size_t cell, float y) { street_[cell] = std::max(street_[cell], y); });
    }
    paved_.assign(grid_.size(), 0);
    for (const Part& part : parts_) {
        // What its routes have open, and how high it lies.
        const assets::TrackCollision& ground = part.district->collision();
        const core::Mat4 back = core::affineInverse(part.place);
        for (const assets::CollisionTriangle& t : ground.triangles) {
            core::Vec3 p[3];
            for (size_t k = 0; k < 3; ++k) {
                const auto& v = ground.vertices[t.vertices[k]];
                p[k] = part.place.transformPoint({v[0], v[1], v[2]});
            }
            raster(grid_, p[0], p[1], p[2], [&](size_t cell, float y) {
                const core::Vec3 middle =
                    back.transformPoint({grid_.minX + (float(cell % size_t(grid_.columns)) + 0.5f) * CityGrid::kCell, 0,
                                         grid_.minZ + (float(cell / size_t(grid_.columns)) + 0.5f) * CityGrid::kCell});
                if (!part.district->open(middle.x, middle.z)) return;
                marks_[cell] |= kOpen | kCovered;
                ground_[cell] = std::max(ground_[cell], y);
            });
        }
        // Its scenery's ground, from the start route's layers.
        const std::string lower = core::toLower(part.track);
        files.mount("tracks/" + part.track + ".dat");
        const auto tdf = files.read(lower + ".tdf");
        if (!tdf) continue;
        const assets::TrackDefinition track = assets::parseTdf(*tdf, lower + ".tdf");
        if (track.routes.empty()) continue;
        assets::TrackMaterials materials;
        const std::string world = core::toLower(track.routes[0].world);
        const std::string base = lower + "_" + world.substr(0, world.rfind('.')) + ".d8m";
        if (const auto d8m = files.read(base)) materials = assets::parseTrackMaterials(*d8m, base);
        const auto isRoad = [&](uint32_t material) {
            const int32_t m = material < materials.remap.size() ? materials.remap[material] : -1;
            return m >= 0 && size_t(m) < materials.materials.size() &&
                   materials.materials[size_t(m)].program == kTarmac;
        };
        for (const assets::TrackFileEntry& e : track.routes[0].files) {
            const std::string name = core::toLower(e.name);
            if (name.size() < 4 || name.substr(name.size() - 4) != ".lyr" || (e.conditions & 1u) != 0 ||
                !layout.isGround(name) || layout.isBackdrop(name))
                continue;
            const auto data = files.readLoose("tracks/" + part.track + "/" + part.track + "_" +
                                              e.name.substr(0, e.name.size() - 4) + ".d8g");
            if (!data) continue;
            for (const assets::LayerObject& o : assets::parseD8g(*data, e.name)) {
                if (!o.indexed) continue;
                const bool road = isRoad(o.material);
                const std::vector<uint16_t> indices =
                    assets::triangleList(o.indices.data(), uint32_t(o.indices.size()), o.primitive);
                const std::vector<gfx::Vertex> vertices =
                    convertVertices(o.elements, o.stride, o.vertexCount, o.vertices.data());
                for (const auto& instance : o.instances) {
                    const core::Mat4 place = part.place * core::Mat4::fromArray(instance.data());
                    const core::Vec3 middle =
                        core::Mat4::fromArray(instance.data()).transformPoint({o.sphere[0], o.sphere[1], o.sphere[2]});
                    if (o.sphere[4] > kScenery || layout.isBackdrop(*part.district, middle.x, middle.z, o.sphere[4]))
                        continue;
                    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
                        core::Vec3 p[3];
                        for (size_t k = 0; k < 3; ++k) {
                            const float* v = vertices[indices[i + k]].position;
                            p[k] = place.transformPoint({v[0], v[1], v[2]});
                        }
                        if (std::fabs(faceNormal(p[0], p[1], p[2]).y) < 0.7f) continue;
                        raster(grid_, p[0], p[1], p[2], [&](size_t cell, float y) {
                            marks_[cell] |= kCovered;
                            if (road) paved_[cell] = 1;
                            low_[cell] = low_[cell] == kNone ? y : std::min(low_[cell], y);
                            if (street_[cell] != kNone) scenery_.push_back({uint32_t(cell), y});
                        });
                    }
                }
            }
        }
    }
    std::sort(scenery_.begin(), scenery_.end());
    // The scenery's rim, where the model's land still lies under it.
    std::vector<uint32_t> rim, next;
    for (int r = 1; r + 1 < grid_.rows; ++r) {
        for (int c = 1; c + 1 < grid_.columns; ++c) {
            const size_t cell = grid_.at(c, r);
            if (!(marks_[cell] & kCovered)) rim.push_back(uint32_t(cell));
        }
    }
    for (int ring = 0; ring < 5; ++ring) {
        next.clear();
        for (const uint32_t cell : rim) {
            for (const int side : {-1, 1, -grid_.columns, grid_.columns}) {
                const size_t beside = size_t(int64_t(cell) + side);
                if (beside >= marks_.size() || (marks_[beside] & (kCovered | kRim)) != kCovered) continue;
                marks_[beside] |= kRim;
                next.push_back(uint32_t(beside));
            }
        }
        rim.swap(next);
    }
}

void CityGround::followScenery(const std::vector<assets::CityLayout::Way>& ways) {
    // At the intersections, from the districts' roads out along the streets,
    // over the scenery's own ground: never up a wall, on to a roof or down to
    // the river.
    const auto inWay = [&](uint32_t cell) {
        const float x = grid_.minX + (float(int(cell) % grid_.columns) + 0.5f) * CityGrid::kCell,
                    z = grid_.minZ + (float(int(cell) / grid_.columns) + 0.5f) * CityGrid::kCell;
        return std::any_of(ways.begin(), ways.end(), [&](const assets::CityLayout::Way& way) {
            const float dx = way[1][0] - way[0][0], dz = way[1][1] - way[0][1];
            const float t = std::clamp(((x - way[0][0]) * dx + (z - way[0][1]) * dz) / (dx * dx + dz * dz), 0.0f, 1.0f);
            return std::hypot(x - way[0][0] - dx * t, z - way[0][1] - dz * t) < kWayWidth * 0.5f;
        });
    };
    std::vector<uint32_t> next;
    for (size_t i = 0; i < marks_.size(); ++i) {
        if ((marks_[i] & (kAdded | kOpen)) == kAdded) {
            marks_[i] |= kFollowed;
            ground_[i] = added_[uint32_t(i)].first;
        }
        if (marks_[i] & kOpen) next.push_back(uint32_t(i));
    }
    const int sides[4] = {-1, 1, -grid_.columns, grid_.columns};
    // The scenery's height there nearest to one.
    const auto nearest = [&](uint32_t cell, float to) {
        float best = kNone;
        for (auto it = std::lower_bound(scenery_.begin(), scenery_.end(), std::pair<uint32_t, float>{cell, kNone});
             it != scenery_.end() && it->first == cell; ++it) {
            if (std::fabs(it->second - to) < std::fabs(best - to)) best = it->second;
        }
        return best;
    };
    // And from the city's end: the street outside is raised to the scenery's
    // edge (spreadHeights).
    for (int r = 1; r + 1 < grid_.rows; ++r) {
        for (int c = 1; c + 1 < grid_.columns; ++c) {
            const size_t cell = grid_.at(c, r);
            if (street_[cell] == kNone || (marks_[cell] & (kOpen | kFollowed)) || !(marks_[cell] & kCovered)) continue;
            const bool edge = std::any_of(sides, sides + 4, [&](int side) {
                const size_t beside = size_t(int64_t(cell) + side);
                return street_[beside] != kNone && !(marks_[beside] & kCovered);
            });
            if (!edge || !inWay(uint32_t(cell))) continue;
            const float y = nearest(uint32_t(cell), street_[cell]);
            if (y == kNone || std::fabs(y - street_[cell]) > kEdge) continue;
            marks_[cell] |= kFollowed;
            ground_[cell] = y;
            next.push_back(uint32_t(cell));
        }
    }
    for (size_t n = 0; n < next.size(); ++n) {
        const float from = ground_[next[n]];
        for (const int side : sides) {
            const int64_t cell = int64_t(next[n]) + side;
            if (cell < 0 || cell >= int64_t(marks_.size())) continue;
            const uint32_t c = uint32_t(cell);
            if (street_[c] == kNone || (marks_[c] & (kOpen | kFollowed)) || !inWay(c)) continue;
            if (!(marks_[c] & kCovered)) {  // past the scenery: the model takes over
                continue;
            }
            const float best = nearest(c, from);
            if (best == kNone || std::fabs(best - from) > kStep) continue;
            marks_[c] |= kFollowed;
            ground_[c] = best;
            next.push_back(c);
        }
    }
    scenery_.clear();
    scenery_.shrink_to_fit();
}

void CityGround::spreadHeights() {
    // Where the streets' height is known the model is raised to it; away
    // from there less and less, over as far as the slope needs.
    struct Source {
        float lift, reach;
        int column, row;
    };
    std::vector<Source> sources;
    std::vector<uint32_t> next;
    std::vector<uint32_t> from(marks_.size(), UINT32_MAX);
    const int columns = grid_.columns;
    const auto seed = [&](size_t cell, float amount) {
        const float reach = std::clamp(std::fabs(amount) / kSlope, kReachMin, kReachMax);
        from[cell] = uint32_t(sources.size());
        sources.push_back({amount, reach, int(cell % size_t(columns)), int(cell / size_t(columns))});
        next.push_back(uint32_t(cell));
        lift_[cell] = amount;
        marks_[cell] |= kNear;
    };
    for (int r = 1; r + 1 < grid_.rows; ++r) {
        for (int c = 1; c + 1 < columns; ++c) {
            const size_t cell = grid_.at(c, r);
            const auto sides = {cell - 1, cell + 1, cell - size_t(columns), cell + size_t(columns)};
            if (!(marks_[cell] & (kCovered | kFollowed | kOpen)) && model_[cell] != kNone) {
                // The land at the edge of a district's scenery.
                for (const size_t beside : sides) {
                    if (!(marks_[beside] & kCovered) || (marks_[beside] & kOpen) || low_[beside] == kNone) continue;
                    const float up = low_[beside] - model_[cell];
                    if (std::fabs(up) > kEdge) continue;
                    seed(cell, up);
                    break;
                }
                if (from[cell] != UINT32_MAX) continue;
            }
            if (street_[cell] == kNone || (marks_[cell] & kOpen)) continue;
            if (marks_[cell] & kFollowed) {
                const bool added = (marks_[cell] & kAdded) != 0;
                seed(cell, ground_[cell] - (added ? added_[uint32_t(cell)].second : street_[cell]));
                continue;
            }
            if (marks_[cell] & kCovered) continue;
            for (const size_t beside : sides) {
                if (marks_[beside] & kOpen) {
                    seed(cell, ground_[beside] - street_[cell]);
                    break;
                }
            }
        }
    }
    for (size_t n = 0; n < next.size(); ++n) {
        const uint32_t cell = next[n];
        const Source& s = sources[from[cell]];
        const int c = int(cell % uint32_t(columns)), r = int(cell / uint32_t(columns));
        for (const auto [dc, dr] : {std::pair{-1, 0}, std::pair{1, 0}, std::pair{0, -1}, std::pair{0, 1}}) {
            if (!grid_.holds(c + dc, r + dr)) continue;
            const size_t to = grid_.at(c + dc, r + dr);
            if (from[to] != UINT32_MAX) continue;
            const float far = std::hypot(float(c + dc - s.column), float(r + dr - s.row)) * CityGrid::kCell;
            if (far > s.reach) continue;
            from[to] = from[cell];
            const float t = 1.0f - far / s.reach;
            lift_[to] = s.lift * t * t * (3.0f - 2.0f * t);
            marks_[to] |= kNear;
            next.push_back(uint32_t(to));
        }
    }
    // Smoothed where two of them meet; the known heights stay.
    std::vector<float> other = lift_;
    for (int pass = 0; pass < 12; ++pass) {
        for (int r = 1; r + 1 < grid_.rows; ++r) {
            for (int c = 1; c + 1 < columns; ++c) {
                const size_t cell = grid_.at(c, r);
                if (!(marks_[cell] & kNear) || (marks_[cell] & kFollowed)) continue;
                const Source& s = sources[from[cell]];
                if (s.column == c && s.row == r) continue;
                other[cell] = 0.2f * (lift_[cell] + lift_[cell - 1] + lift_[cell + 1] + lift_[cell - size_t(columns)] +
                                      lift_[cell + size_t(columns)]);
            }
        }
        lift_.swap(other);
        other = lift_;
    }
}

float CityGround::lift(float x, float z) const {
    // Between the middles of the four cells round it.
    const float u = (x - grid_.minX) / CityGrid::kCell - 0.5f, v = (z - grid_.minZ) / CityGrid::kCell - 0.5f;
    const int c = int(std::floor(u)), r = int(std::floor(v));
    if (!grid_.holds(c, r) || !grid_.holds(c + 1, r + 1)) return 0.0f;
    const float s = u - float(c), t = v - float(r);
    return (lift_[grid_.at(c, r)] * (1 - s) + lift_[grid_.at(c + 1, r)] * s) * (1 - t) +
           (lift_[grid_.at(c, r + 1)] * (1 - s) + lift_[grid_.at(c + 1, r + 1)] * s) * t;
}

std::vector<uint8_t> CityGround::shownStreets() const {
    // Not beside a district's own road, where only strips of it would stick
    // out: what is left of the street after shrinking and growing it again.
    constexpr int kSeam = 2;
    constexpr int kStrip = 3;  // cells: narrower than twice this and one is a strip
    std::vector<uint8_t> shown(marks_.size());
    for (size_t i = 0; i < shown.size(); ++i) shown[i] = street_[i] != kNone && !paved_[i] && !(marks_[i] & kOpen);
    const std::vector<uint8_t> all = shown;
    // A box of cells, along the rows and then the columns.
    const auto pass = [&](bool grow) {
        for (const int step : {1, grid_.columns}) {
            const std::vector<uint8_t> from = shown;
            for (int r = kStrip; r + kStrip < grid_.rows; ++r) {
                for (int c = kStrip; c + kStrip < grid_.columns; ++c) {
                    const size_t i = grid_.at(c, r);
                    uint8_t value = from[i];
                    for (int k = -kStrip; k <= kStrip && value != uint8_t(grow); ++k)
                        value = from[size_t(int64_t(i) + int64_t(k) * step)];
                    shown[i] = value;
                }
            }
        }
    };
    pass(false);
    pass(true);
    for (size_t i = 0; i < shown.size(); ++i) {
        shown[i] = shown[i] && all[i];
        // (Away from the districts all of it is.)
        if (all[i] && !(marks_[i] & kCovered)) shown[i] = 1;
    }
    // A little way in under the district's road, which ends between cells.
    for (int r = kSeam; r + kSeam < grid_.rows; ++r) {
        for (int c = kSeam; c + kSeam < grid_.columns; ++c) {
            const size_t i = grid_.at(c, r);
            if (street_[i] == kNone || (marks_[i] & kCovered)) continue;
            for (int dr = -kSeam; dr <= kSeam; ++dr) {
                for (int dc = -kSeam; dc <= kSeam; ++dc) {
                    const size_t beside = grid_.at(c + dc, r + dr);
                    if (street_[beside] != kNone) shown[beside] = 1;
                }
            }
        }
    }
    return shown;
}

void CityGround::layGround() {
    const auto marks = [&](const core::Vec3& p) {
        const auto cell = grid_.cell(p.x, p.z);
        return cell ? marks_[*cell] : uint8_t(0);
    };
    // Whether any of a box's cells is near a district: by a summed table.
    const int columns = grid_.columns + 1;
    std::vector<uint32_t> sum(size_t(columns) * size_t(grid_.rows + 1), 0);
    for (int r = 0; r < grid_.rows; ++r) {
        uint32_t line = 0;
        for (int c = 0; c < grid_.columns; ++c) {
            line += marks_[grid_.at(c, r)] != 0;
            sum[size_t(r + 1) * size_t(columns) + size_t(c + 1)] =
                sum[size_t(r) * size_t(columns) + size_t(c + 1)] + line;
        }
    }
    const auto touches = [&](const Triangle& t) {
        const auto [x0, x1] = std::minmax({t.corners[0].at.x, t.corners[1].at.x, t.corners[2].at.x});
        const auto [z0, z1] = std::minmax({t.corners[0].at.z, t.corners[1].at.z, t.corners[2].at.z});
        const int c0 = std::clamp(grid_.column(x0), 0, grid_.columns),
                  c1 = std::clamp(grid_.column(x1) + 1, 0, grid_.columns),
                  r0 = std::clamp(grid_.row(z0), 0, grid_.rows), r1 = std::clamp(grid_.row(z1) + 1, 0, grid_.rows);
        const auto s = [&](int c, int r) { return sum[size_t(r) * size_t(columns) + size_t(c)]; };
        return s(c1, r1) - s(c0, r1) - s(c1, r0) + s(c0, r0) != 0;
    };
    // Whether it is neither wholly in the raster nor wholly out of it.
    const auto atRim = [&](const Triangle& t) {
        const auto [x0, x1] = std::minmax({t.corners[0].at.x, t.corners[1].at.x, t.corners[2].at.x});
        const auto [z0, z1] = std::minmax({t.corners[0].at.z, t.corners[1].at.z, t.corners[2].at.z});
        const int c0 = grid_.column(x0), c1 = grid_.column(x1), r0 = grid_.row(z0), r1 = grid_.row(z1);
        return !(grid_.holds(c0, r0) && grid_.holds(c1, r1)) && c1 >= 0 && r1 >= 0 && c0 < grid_.columns &&
               r0 < grid_.rows;
    };
    const std::vector<uint8_t> shown = shownStreets();
    const std::function<void(const Triangle&, bool, bool, int)> lay = [&](const Triangle& t, bool street, bool added,
                                                                          int depth) {
        const bool fine = touches(t);
        if (depth < 24 && (fine || atRim(t))) {
            int longest = 0;
            float length = 0;
            for (int k = 0; k < 3; ++k) {
                const core::Vec3 d = t.corners[(k + 1) % 3].at - t.corners[k].at;
                const float l = std::hypot(d.x, d.z);
                if (l > length) length = l, longest = k;
            }
            // (Over a district's hills it follows their every bump.)
            const bool over = street && std::any_of(t.corners, t.corners + 3,
                                                    [&](const Corner& c) { return (marks(c.at) & kFollowed) != 0; });
            if (length > (over ? 0.5f * kFine : fine ? kFine : kCoarse)) {
                const Corner &a = t.corners[longest], &b = t.corners[(longest + 1) % 3],
                             &c = t.corners[(longest + 2) % 3];
                Corner m = a;
                m.at = (a.at + b.at) * 0.5f;
                m.normal = (a.normal + b.normal) * 0.5f;
                for (int k = 0; k < 2; ++k) m.uv[k] = 0.5f * (a.uv[k] + b.uv[k]);
                for (int k = 0; k < 4; ++k) m.colour[k] = uint8_t((int(a.colour[k]) + int(b.colour[k])) / 2);
                lay({{a, m, c}, t.material}, street, added, depth + 1);
                lay({{m, b, c}, t.material}, street, added, depth + 1);
                return;
            }
        }
        const core::Vec3 middle = (t.corners[0].at + t.corners[1].at + t.corners[2].at) * (1.0f / 3.0f);
        const uint8_t seen[4] = {marks(t.corners[0].at), marks(t.corners[1].at), marks(t.corners[2].at), marks(middle)};
        const auto all = [&](auto&& test) { return std::all_of(seen, seen + 4, test); };
        if (all([](uint8_t m) { return (m & kOpen) != 0; })) return;
        // The city's own street makes way for an added one.
        if (street && !added) {
            const bool raised = std::fabs(lift(middle.x, middle.z)) > 50.0f;
            if (raised && all([](uint8_t m) { return (m & kAdded) != 0; })) return;
        }
        // The land goes where a district has its own (but for the rim), a street only where
        // it leads nowhere there.
        if (all([&](uint8_t m) { return (m & kCovered) && !(street ? m & kFollowed : m & kRim); })) return;
        Triangle laid = t;
        for (Corner& c : laid.corners) {
            const uint8_t m = marks(c.at);
            if (added) {
                // As high as it is to be, already, but for the bumps of the district's ground.
                const auto cell = grid_.cell(c.at.x, c.at.z);
                const auto raise = cell ? raised_.find(uint32_t(*cell)) : raised_.end();
                if (raise != raised_.end()) c.at.y += raise->second;
                continue;
            }
            c.at.y += lift(c.at.x, c.at.z);
            // The land under an added street, clear of it.
            for (const float dx : {0.0f, -kFine, kFine}) {
                for (const float dz : {0.0f, -kFine, kFine}) {
                    const auto cell = grid_.cell(c.at.x + dx, c.at.z + dz);
                    if (!cell || !(marks_[*cell] & kAdded)) continue;
                    const float y = added_[uint32_t(*cell)].first - 25.0f;
                    // (Beside it only what would stick out of it: no bank is cut away.)
                    if ((dx == 0 && dz == 0) || c.at.y < y + 100.0f) c.at.y = std::min(c.at.y, y);
                }
            }
            // Just under what the district draws.
            if (!(m & kCovered)) continue;
            const auto cell = grid_.cell(c.at.x, c.at.z);
            const bool followed = street && (m & (kFollowed | kOpen));
            if (!followed && low_[*cell] != kNone) c.at.y = low_[*cell];
            // (Just under it where the district's own road begins, too: no gap between the two.)
            c.at.y += !followed ? -30.0f : paved_[*cell] ? -5.0f : 15.0f;
        }
        // Where the district has a road of its own, its road is the one seen.
        const auto at = grid_.cell(middle.x, middle.z);
        const bool hidden = street && !added && at && !shown[*at];
        laid_.push_back(laid);
        laidStreet_.push_back(street ? hidden ? 2 : 1 : 0);
    };
    for (size_t i = 0; i < streets_.size(); ++i) lay(streets_[i], true, i >= cityStreets_, 0);
    for (const Triangle& t : land_) lay(t, false, false, 0);
    for (size_t i = 0; i < laid_.size(); ++i) {
        const Triangle& t = laid_[i];
        if (underScenery(t, laidStreet_[i] != 0)) continue;
        if (isWater(materials_[t.material])) continue;
        if (std::fabs(faceNormal(t.corners[0].at, t.corners[1].at, t.corners[2].at).y) < 0.7f) continue;
        raster(grid_, t.corners[0].at, t.corners[1].at, t.corners[2].at, [&](size_t cell, float y) {
            if (!(marks_[cell] & kOpen)) ground_[cell] = std::max(ground_[cell], y);
        });
    }
}

bool CityGround::underScenery(const Triangle& t, bool street) const {
    if (street) return false;
    const core::Vec3 middle = (t.corners[0].at + t.corners[1].at + t.corners[2].at) * (1.0f / 3.0f);
    const auto cell = grid_.cell(middle.x, middle.z);
    return cell && (marks_[*cell] & kCovered);
}

bool CityGround::drivable(float x, float z, float height) const {
    const auto cell = grid_.cell(x, z);
    return cell && ground_[*cell] != kNone && std::fabs(ground_[*cell] - height) < kLevel;
}

uint8_t CityGround::surfaceFor(const assets::CollisionSurface& s) {
    auto& all = collision_.surfaces;
    for (size_t i = 0; i < all.size(); ++i) {
        const assets::CollisionSurface& o = all[i];
        if (o.type == s.type && o.mu == s.mu && o.restitution == s.restitution && o.low == s.low && o.high == s.high)
            return uint8_t(i);
    }
    if (all.size() < 255) all.push_back(s);
    return uint8_t(all.size() - 1);
}

void CityGround::addWall(const core::Vec3& a, const core::Vec3& b, core::Vec3 inwards, uint8_t surface) {
    const core::Vec3 p = toWorld_.transformPoint(a), q = toWorld_.transformPoint(b), n = turned(toWorld_, inwards);
    assets::CollisionEdge edge;
    edge.surface = surface;
    edge.point = {p.x, p.y, p.z, 1};
    edge.normal = {n.x, 0, n.z, 1};
    collision_.edges.push_back(edge);
    edge.point = {q.x, q.y, q.z, 1};
    edge.normal[3] = 0;  // the chain ends
    collision_.edges.push_back(edge);
}

void CityGround::addDistrictCollision() {
    for (const Part& part : parts_) {
        const assets::TrackCollision& c = part.district->collision();
        std::vector<uint8_t> surfaces;
        for (const assets::CollisionSurface& s : c.surfaces) surfaces.push_back(surfaceFor(s));
        const auto surface = [&](uint8_t s) { return s < surfaces.size() ? surfaces[s] : uint8_t(0); };
        const uint32_t first = uint32_t(collision_.vertices.size());
        const core::Mat4 place = toWorld_ * part.place;
        for (const auto& v : c.vertices) {
            const core::Vec3 p = place.transformPoint({v[0], v[1], v[2]});
            collision_.vertices.push_back({p.x, p.y, p.z});
        }
        for (assets::CollisionTriangle t : c.triangles) {
            for (uint32_t& v : t.vertices) v += first;
            const core::Vec3 n = turned(place, {t.normal[0], t.normal[1], t.normal[2]});
            t.normal = {n.x, n.y, n.z};
            t.surface = surface(t.surface);
            collision_.triangles.push_back(t);
        }
        // Its walls, but for where a street leads on behind them.
        for (size_t i = 0; i + 1 < c.edges.size(); ++i) {
            const assets::CollisionEdge &a = c.edges[i], &b = c.edges[i + 1];
            if (a.endsChain()) continue;
            const core::Vec3 p = part.place.transformPoint({a.point[0], a.point[1], a.point[2]}),
                             q = part.place.transformPoint({b.point[0], b.point[1], b.point[2]}),
                             n = turned(part.place, {a.normal[0], a.normal[1], a.normal[2]});
            const int pieces = std::max(1, int(std::hypot(q.x - p.x, q.z - p.z) / 200.0f));
            const auto stands = [&](int piece) {
                const core::Vec3 m = p + (q - p) * ((float(piece) + 0.5f) / float(pieces));
                for (const float behind : {150.0f, 300.0f, 450.0f}) {
                    if (!drivable(m.x - n.x * behind, m.z - n.z * behind, m.y)) return true;
                }
                return false;
            };
            for (int from = 0; from < pieces; ++from) {
                if (!stands(from)) continue;
                int to = from + 1;
                while (to < pieces && stands(to)) ++to;
                addWall(p + (q - p) * (float(from) / float(pieces)), p + (q - p) * (float(to) / float(pieces)), n,
                        surface(a.surface));
                from = to;
            }
        }
    }
}

void CityGround::addOutline() {
    assets::CollisionSurface road;
    const uint8_t ground = surfaceFor(road);
    std::unordered_map<uint64_t, uint32_t> known;
    const auto vertex = [&](const core::Vec3& at) {
        const auto w = whole(at);
        const uint64_t key = (uint64_t(uint32_t(w[0] + 1000000)) << 42) ^ (uint64_t(uint32_t(w[2] + 1000000)) << 20) ^
                             uint64_t(uint32_t(w[1] + 500000));
        const auto [it, isNew] = known.emplace(key, uint32_t(collision_.vertices.size()));
        if (isNew) {
            const core::Vec3 p = toWorld_.transformPoint(at);
            collision_.vertices.push_back({p.x, p.y, p.z});
        }
        return it->second;
    };
    for (size_t i = 0; i < laid_.size(); ++i) {
        const Triangle& t = laid_[i];
        if (underScenery(t, laidStreet_[i] != 0)) continue;
        if (isWater(materials_[t.material])) continue;
        core::Vec3 p[3] = {t.corners[0].at, t.corners[1].at, t.corners[2].at};
        const core::Vec3 n = faceNormal(p[0], p[1], p[2]);
        if (std::fabs(n.y) < 0.7f) continue;
        const core::Vec3 middle = (p[0] + p[1] + p[2]) * (1.0f / 3.0f);
        const auto cell = grid_.cell(middle.x, middle.z);
        if (!cell) continue;
        // Wholly under other land.
        const auto under = [&](const core::Vec3& at) {
            const auto there = grid_.cell(at.x, at.z);
            return !there || ground_[*there] - at.y > kLevel;
        };
        if (!laidStreet_[i] && under(middle) && std::all_of(p, p + 3, under)) continue;
        assets::CollisionTriangle c;
        c.surface = ground;
        for (size_t k = 0; k < 3; ++k) c.vertices[k] = vertex(p[k]);
        if (n.y < 0) std::swap(c.vertices[1], c.vertices[2]);
        const core::Vec3 up = turned(toWorld_, n.y < 0 ? n * -1.0f : n);
        c.normal = {up.x, up.y, up.z};
        collision_.triangles.push_back(c);
        // A side with nothing to drive on beyond it.
        for (size_t k = 0; k < 3; ++k) {
            const core::Vec3 &a = p[k], &b = p[(k + 1) % 3], &other = p[(k + 2) % 3];
            core::Vec3 in{-(b.z - a.z), 0, b.x - a.x};
            const float length = std::hypot(in.x, in.z);
            if (length < 5.0f) continue;
            in = in * ((in.x * (other.x - a.x) + in.z * (other.z - a.z) < 0 ? -1.0f : 1.0f) / length);
            const int pieces = std::max(1, int(length / 400.0f));
            const auto stands = [&](int piece) {
                const core::Vec3 m = a + (b - a) * ((float(piece) + 0.5f) / float(pieces));
                // (Past the raster's own slack, and over a gap of a few metres.)
                return !drivable(m.x - in.x * 300.0f, m.z - in.z * 300.0f, m.y) &&
                       !drivable(m.x - in.x * 500.0f, m.z - in.z * 500.0f, m.y);
            };
            for (int from = 0; from < pieces; ++from) {
                if (!stands(from)) continue;
                int to = from + 1;
                while (to < pieces && stands(to)) ++to;
                addWall(a + (b - a) * (float(from) / float(pieces)), a + (b - a) * (float(to) / float(pieces)), in,
                        ground);
                from = to;
            }
        }
    }
}

void CityGround::placeBuildings() {
    // Whole things (faces that share a corner), each kept or not and raised
    // as the ground under it is.
    std::vector<uint32_t> joined(buildings_.size());
    std::iota(joined.begin(), joined.end(), 0u);
    const auto root = [&](uint32_t i) {
        while (joined[i] != i) i = joined[i] = joined[joined[i]];
        return i;
    };
    std::map<std::array<int, 3>, uint32_t> at;
    for (uint32_t i = 0; i < buildings_.size(); ++i) {
        for (const Corner& c : buildings_[i].corners) {
            const auto [it, isNew] = at.emplace(whole(c.at), i);
            if (!isNew) joined[root(i)] = root(it->second);
        }
    }
    struct Box {
        core::Vec3 low{1e30f, 1e30f, 1e30f}, high{-1e30f, -1e30f, -1e30f};
    };
    std::unordered_map<uint32_t, Box> boxes;
    for (uint32_t i = 0; i < buildings_.size(); ++i) {
        Box& b = boxes[root(i)];
        for (const Corner& c : buildings_[i].corners) {
            b.low = {std::min(b.low.x, c.at.x), std::min(b.low.y, c.at.y), std::min(b.low.z, c.at.z)};
            b.high = {std::max(b.high.x, c.at.x), std::max(b.high.y, c.at.y), std::max(b.high.z, c.at.z)};
        }
    }
    assets::CollisionSurface wall;
    const uint8_t surface = surfaceFor(wall);
    std::vector<Triangle> kept;
    for (uint32_t i = 0; i < buildings_.size(); ++i) {
        Triangle t = buildings_[i];
        const Box& b = boxes[root(i)];
        const core::Vec3 middle = (b.low + b.high) * 0.5f;
        bool district = false;
        for (const core::Vec3& p :
             {middle, b.low, b.high, core::Vec3{b.low.x, 0, b.high.z}, core::Vec3{b.high.x, 0, b.low.z}}) {
            const auto cell = grid_.cell(p.x, p.z);
            district = district || (cell && (marks_[*cell] & (kOpen | kCovered)));
        }
        if (district) continue;
        const float up = lift(middle.x, middle.z);
        for (Corner& c : t.corners) c.at.y += up;
        kept.push_back(t);
        const std::string material = core::toLower(materials_[t.material]);
        if (contains(material, "tree") || contains(material, "pylon") || contains(material, "crane")) continue;
        const core::Vec3 &p = t.corners[0].at, &q = t.corners[1].at, &r = t.corners[2].at;
        if (std::fabs(faceNormal(p, q, r).y) > 0.3f) continue;
        const float low = std::min({p.y, q.y, r.y}), high = std::max({p.y, q.y, r.y});
        const auto cell = grid_.cell((p.x + q.x + r.x) / 3.0f, (p.z + q.z + r.z) / 3.0f);
        const float ground = cell && ground_[*cell] != kNone ? ground_[*cell] : b.low.y + up;
        if (low > ground + 200.0f || high < ground + 50.0f) continue;
        // Its foot: the two corners farthest apart.
        const core::Vec3* ends[3][2] = {{&p, &q}, {&q, &r}, {&r, &p}};
        const auto far = [](const core::Vec3* const* e) { return std::hypot(e[1]->x - e[0]->x, e[1]->z - e[0]->z); };
        const auto* longest = ends[0];
        for (const auto& e : ends) {
            if (far(e) > far(longest)) longest = e;
        }
        if (far(longest) < 30.0f) continue;
        core::Vec3 out = (t.corners[0].normal + t.corners[1].normal + t.corners[2].normal) * (1.0f / 3.0f);
        core::Vec3 n{-(longest[1]->z - longest[0]->z), 0, longest[1]->x - longest[0]->x};
        n = n * ((n.x * out.x + n.z * out.z < 0 ? -1.0f : 1.0f) / far(longest));
        addWall({longest[0]->x, ground, longest[0]->z}, {longest[1]->x, ground, longest[1]->z}, n, surface);
    }
    buildings_ = std::move(kept);
}

void CityGround::addRoads() {
    for (const Part& part : parts_) {
        const core::Mat4 place = toWorld_ * part.place;
        for (const auto& road : part.district->roads()) {
            const core::Vec3 p = place.transformPoint({road.position[0], road.position[1], road.position[2]}),
                             d = turned(place, {road.along[0], road.along[1], road.along[2]});
            roads_.push_back({{p.x, p.y, p.z}, {d.x, 0, d.z}});
        }
        for (const auto& line : part.district->roadLines()) {
            auto& out = roadLines_.emplace_back();
            for (const auto& v : line) {
                const core::Vec3 p = place.transformPoint({v[0], v[1], v[2]});
                out.push_back({p.x, p.y, p.z});
            }
        }
    }
    // The city's streets: along each triangle as the model has it, which
    // spans its street from side to side.
    for (const Triangle& t : streets_) {
        const core::Vec3* c[3] = {&t.corners[0].at, &t.corners[1].at, &t.corners[2].at};
        const auto side = [&](size_t k) {
            return std::hypot(c[(k + 1) % 3]->x - c[k]->x, c[(k + 1) % 3]->z - c[k]->z);
        };
        size_t shortest = 0, longest = 0;
        for (size_t k = 1; k < 3; ++k) {
            if (side(k) < side(shortest)) shortest = k;
            if (side(k) > side(longest)) longest = k;
        }
        // From the middle of the side across the street to the diagonal's,
        // which is the middle of the street too.
        const core::Vec3 a = (*c[shortest] + *c[(shortest + 1) % 3]) * 0.5f;
        const core::Vec3 b = (*c[longest] + *c[(longest + 1) % 3]) * 0.5f;
        const core::Vec3 along{b.x - a.x, 0, b.z - a.z};
        const float length = std::hypot(along.x, along.z);
        if (length < 500.0f) continue;
        bool drawn = false;
        for (float s = 0; s < 1.0f; s += std::min(1.0f, 1500.0f / length)) {
            const core::Vec3 m = a + (b - a) * s;
            const auto cell = grid_.cell(m.x, m.z);
            const uint8_t seen = cell ? marks_[*cell] : uint8_t(0);
            if (!cell || (seen & kOpen) || ((seen & kCovered) && !(seen & kFollowed)) || ground_[*cell] == kNone) {
                drawn = false;
                continue;
            }
            const core::Vec3 p = toWorld_.transformPoint({m.x, ground_[*cell], m.z}),
                             d = turned(toWorld_, along * (1.0f / length));
            roads_.push_back({{p.x, p.y, p.z}, {d.x, 0, d.z}});
            const core::Vec3 e = toWorld_.transformPoint(a + (b - a) * std::min(1.0f, s + 1500.0f / length));
            if (!drawn) roadLines_.push_back({{p.x, p.y, p.z}});
            roadLines_.back().push_back({e.x, p.y, e.z});
            drawn = true;
        }
    }
}

void CityGround::makeMeshes() {
    struct Key {
        uint16_t material;
        int x, z;
        bool operator<(const Key& o) const { return std::tie(material, x, z) < std::tie(o.material, o.x, o.z); }
    };
    std::map<Key, std::vector<const Triangle*>> chunks;
    const auto add = [&](const std::vector<Triangle>& list) {
        for (const Triangle& t : list) {
            const core::Vec3 m = (t.corners[0].at + t.corners[1].at + t.corners[2].at) * (1.0f / 3.0f);
            chunks[{t.material, int(std::floor(m.x / kChunk)), int(std::floor(m.z / kChunk))}].push_back(&t);
        }
    };
    std::vector<Triangle> seen;
    for (size_t i = 0; i < laid_.size(); ++i) {
        if (laidStreet_[i] != 2) seen.push_back(laid_[i]);
    }
    add(seen);
    add(buildings_);
    for (const auto& [key, triangles] : chunks) {
        for (size_t first = 0; first < triangles.size(); first += 20000) {
            Mesh mesh;
            mesh.material = materials_[key.material];
            core::Vec3 low{1e30f, 1e30f, 1e30f}, high{-1e30f, -1e30f, -1e30f};
            for (size_t i = first; i < std::min(first + 20000, triangles.size()); ++i) {
                for (const Corner& c : triangles[i]->corners) {
                    const core::Vec3 p = toWorld_.transformPoint(c.at), n = turned(toWorld_, c.normal);
                    gfx::Vertex v{};
                    v.position[0] = p.x, v.position[1] = p.y, v.position[2] = p.z;
                    v.normal[0] = n.x, v.normal[1] = n.y, v.normal[2] = n.z;
                    std::copy(c.colour, c.colour + 4, v.colour);
                    std::copy(c.uv, c.uv + 2, v.uv);
                    mesh.indices.push_back(uint16_t(mesh.vertices.size()));
                    mesh.vertices.push_back(v);
                    low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
                    high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
                }
            }
            mesh.centre = (low + high) * 0.5f;
            mesh.radius = 0.5f * std::sqrt(core::dot(high - low, high - low));
            meshes_.push_back(std::move(mesh));
        }
    }
}

void CityGround::closeRoads() {
    const int columns = grid_.columns;
    const auto open = [&](size_t cell) { return ground_[cell] != kNone; };
    // The districts' roads no race drives, but for strips beside open ones.
    std::vector<uint8_t> closed(marks_.size(), 0);
    for (size_t i = 0; i < closed.size(); ++i) closed[i] = paved_[i] && !(marks_[i] & (kOpen | kFollowed));
    for (int pass = 0; pass < 6; ++pass) {
        const bool shrink = pass < 3;
        std::vector<uint8_t> next = closed;
        for (int r = 1; r + 1 < grid_.rows; ++r) {
            for (int c = 1; c + 1 < columns; ++c) {
                const size_t i = grid_.at(c, r);
                const auto w = size_t(columns);
                if (shrink)
                    next[i] = closed[i] && closed[i - 1] && closed[i + 1] && closed[i - w] && closed[i + w];
                else if (!closed[i] && paved_[i] && !(marks_[i] & (kOpen | kFollowed)))
                    next[i] = closed[i - 1] || closed[i + 1] || closed[i - w] || closed[i + w];
            }
        }
        closed.swap(next);
    }
    const auto ends = [&](size_t cell) {  // the city's street, under a district's scenery
        return street_[cell] != kNone && (marks_[cell] & kCovered) && !(marks_[cell] & (kOpen | kFollowed)) &&
               !(marks_[cell] & kAdded);
    };
    // The cells on the near side of an end, in groups.
    enum : uint8_t { kDistricts = 1, kCitys = 2 };
    std::vector<uint8_t> edge(marks_.size(), 0);
    for (int r = 1; r + 1 < grid_.rows; ++r) {
        for (int c = 1; c + 1 < columns; ++c) {
            const size_t i = grid_.at(c, r);
            if (!open(i)) continue;
            for (const size_t beside : {i - 1, i + 1, i - size_t(columns), i + size_t(columns)}) {
                if ((marks_[i] & kOpen) && closed[beside]) edge[i] = kDistricts;
                // (Not under a quay or a bridge.)
                if (!(marks_[i] & kCovered) && street_[i] != kNone && ends(beside) && low_[beside] != kNone &&
                    std::fabs(low_[beside] - ground_[i]) < kEdge)
                    edge[i] = kCitys;
            }
        }
    }
    for (size_t first = 0; first < edge.size(); ++first) {
        const uint8_t kind = edge[first];
        if (!kind) continue;
        std::vector<size_t> group = {first};
        edge[first] = 0;
        for (size_t n = 0; n < group.size(); ++n) {
            const int c = int(group[n] % size_t(columns)), r = int(group[n] / size_t(columns));
            for (int dr = -2; dr <= 2; ++dr) {
                for (int dc = -2; dc <= 2; ++dc) {
                    if (!grid_.holds(c + dc, r + dr) || edge[grid_.at(c + dc, r + dr)] != kind) continue;
                    edge[grid_.at(c + dc, r + dr)] = 0;
                    group.push_back(grid_.at(c + dc, r + dr));
                }
            }
        }
        // The line through them.
        const auto place = [&](size_t cell) {
            return core::Vec3{grid_.minX + (float(cell % size_t(columns)) + 0.5f) * CityGrid::kCell, ground_[cell],
                              grid_.minZ + (float(cell / size_t(columns)) + 0.5f) * CityGrid::kCell};
        };
        core::Vec3 middle{0, 0, 0};
        for (const size_t cell : group) middle = middle + place(cell) * (1.0f / float(group.size()));
        float xx = 0, zz = 0, xz = 0;
        for (const size_t cell : group) {
            const core::Vec3 d = place(cell) - middle;
            xx += d.x * d.x, zz += d.z * d.z, xz += d.x * d.z;
        }
        const float angle = 0.5f * std::atan2(2.0f * xz, xx - zz);
        const core::Vec3 along{std::cos(angle), 0, std::sin(angle)}, across{-along.z, 0, along.x};
        float low = 0, high = 0;
        for (const size_t cell : group) {
            const float t = core::dot(place(cell) - middle, along);
            low = std::min(low, t), high = std::max(high, t);
        }
        if (high - low < kBarrierMin || high - low > kBarrierMax) continue;
        // A road goes on behind it; a verge does not.
        const auto goesOn = [&](float side) {
            for (const float far : {1000.0f, 1750.0f, 2500.0f}) {
                const core::Vec3 p = middle + across * (side * far);
                const auto cell = grid_.cell(p.x, p.z);
                if (!cell || !(kind == kDistricts ? closed[*cell] != 0 : ends(*cell))) return false;
            }
            return true;
        };
        const float side = goesOn(1.0f) ? 1.0f : goesOn(-1.0f) ? -1.0f : 0.0f;
        if (side == 0.0f) continue;
        const core::Vec3 at = middle + across * (side * kBarrierBack);
        addBarrier(at + along * low, at + along * high);
    }
}

void CityGround::addBarrier(const core::Vec3& a, const core::Vec3& b) {
    // Concrete blocks, red and white boards on them.
    const float length = std::hypot(b.x - a.x, b.z - a.z);
    const core::Vec3 along = core::Vec3{b.x - a.x, 0, b.z - a.z} * (1.0f / length), across{-along.z, 0, along.x};
    Mesh mesh;
    const auto quad = [&](const std::array<core::Vec3, 4>& p, const core::Vec3& normal, BarrierColour colour) {
        const uint16_t first = uint16_t(mesh.vertices.size());
        const core::Vec3 n = turned(toWorld_, normal);
        for (const core::Vec3& at : p) {
            const core::Vec3 w = toWorld_.transformPoint(at);
            gfx::Vertex v{};
            v.position[0] = w.x, v.position[1] = w.y, v.position[2] = w.z;
            v.normal[0] = n.x, v.normal[1] = n.y, v.normal[2] = n.z;
            std::fill(v.colour, v.colour + 4, uint8_t(255));
            v.uv[0] = (float(colour) + 0.5f) / float(kBarrierColours.size());
            v.uv[1] = 0.5f;
            mesh.vertices.push_back(v);
        }
        for (const int k : {0, 1, 2, 0, 2, 3}) mesh.indices.push_back(uint16_t(first + k));
    };
    const auto box = [&](const core::Vec3& from, float size, float bottom, float top, float half,
                         BarrierColour colour) {
        const core::Vec3 up{0, 1, 0}, s = across * half, e = from + along * size;
        const auto at = [&](const core::Vec3& p, const core::Vec3& side, float y) { return p + side + up * y; };
        const core::Vec3 none{0, 0, 0}, back = none - s;
        for (const auto& [side, normal] : {std::pair{s, across}, std::pair{back, none - across}})
            quad({at(from, side, bottom), at(e, side, bottom), at(e, side, top), at(from, side, top)}, normal, colour);
        quad({at(from, back, top), at(from, s, top), at(e, s, top), at(e, back, top)}, up, colour);
        quad({at(from, back, bottom), at(from, s, bottom), at(from, s, top), at(from, back, top)}, none - along,
             colour);
        quad({at(e, back, bottom), at(e, s, bottom), at(e, s, top), at(e, back, top)}, along, colour);
    };
    const int blocks = std::max(1, int(std::ceil(length / kBlock)));
    float y = a.y;
    for (int i = 0; i < blocks; ++i) {
        core::Vec3 from = a + along * (kBlock * float(i));
        const core::Vec3 middle = from + along * (0.5f * kBlock);
        const auto cell = grid_.cell(middle.x, middle.z);
        if (cell && ground_[*cell] != kNone) y = ground_[*cell];
        from.y = y;
        box(from, kBlock - 20.0f, -40.0f, 75.0f, 28.0f, BarrierColour::Concrete);
        for (int k = 0; k < 4; ++k) {
            const bool red = (k & 1) != 0;
            box(from + along * (float(k) * (kBlock - 20.0f) * 0.25f), (kBlock - 20.0f) * 0.25f, 85.0f, 110.0f, 5.0f,
                red ? BarrierColour::Red : BarrierColour::White);
        }
        for (const float post : {0.15f, 0.85f})
            box(from + along * (post * (kBlock - 20.0f)), 8.0f, 75.0f, 85.0f, 4.0f, BarrierColour::Post);
    }
    core::Vec3 low{1e30f, 1e30f, 1e30f}, high{-1e30f, -1e30f, -1e30f};
    for (const gfx::Vertex& v : mesh.vertices) {
        low = {std::min(low.x, v.position[0]), std::min(low.y, v.position[1]), std::min(low.z, v.position[2])};
        high = {std::max(high.x, v.position[0]), std::max(high.y, v.position[1]), std::max(high.z, v.position[2])};
    }
    mesh.centre = (low + high) * 0.5f;
    mesh.radius = 0.5f * std::sqrt(core::dot(high - low, high - low));
    meshes_.push_back(std::move(mesh));
}

std::optional<float> CityGround::street(size_t part, float x, float z) const {
    const core::Vec3 p = parts_[part].place.transformPoint({x, 0, z});
    const auto cell = grid_.cell(p.x, p.z);
    if (!cell || !(marks_[*cell] & kFollowed)) return std::nullopt;
    const core::Vec3 back = core::affineInverse(parts_[part].place).transformPoint({p.x, ground_[*cell], p.z});
    return back.y;
}

} // namespace scene
