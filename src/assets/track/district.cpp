#include "assets/track/district.h"

#include "assets/track/intro_camera.h"
#include "core/text.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <map>
#include <stdexcept>
#include <utility>

namespace assets {

namespace {

constexpr float kCell = 100.0f;   // cm: a cell of the map
constexpr float kPiece = 200.0f;  // a wall is kept or dropped in pieces about this long
// Where road is looked for, before a wall (any of them) and behind it (all:
// a strip between two roads keeps the walls on both its sides).
constexpr float kBefore[] = {75.0f, 150.0f, 225.0f, 300.0f};
constexpr float kBehind[] = {50.0f, 100.0f, 175.0f, 250.0f};

using Point = std::array<float, 3>;

Point between(const Point& a, const Point& b, float t) {
    return {a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t};
}

// A loop's last point is nearer than this to its first, cm.
constexpr float kLoopGap = 5000.0f;

// How many of a line's points are raced: a point-to-point's run on past its finish.
size_t pointsRaced(const RouteSpline& spline, const std::vector<SplinePoint>& line) {
    return spline.pointToPointFinish >= 0 ? std::min(line.size(), size_t(spline.pointToPointFinish) + 1) : line.size();
}

} // namespace

bool isReverseRoute(const std::string& world) {
    return core::toLower(world).find("_rev") != std::string::npos;
}

std::string joinedTrack(const std::string& track) {
    const auto joined = readByTrack("joined-districts.toml");
    const auto it = joined.find(core::toLower(track));
    return it == joined.end() ? std::string() : it->second;
}

District::District(const std::vector<DistrictRoute>& routes) {
    if (routes.empty() || routes[0].collision.vertices.empty()) throw std::runtime_error("a district without ground");
    collision_ = routes[0].collision;
    markGround();
    open_.assign(ground_.size(), 0);
    for (size_t i = 0; i < routes.size(); ++i) {
        const Cells cells = reached(routes[i]);
        for (size_t c = 0; c < cells.size(); ++c) open_[c] |= cells[c];
        if (i == 0) firstRouteArea_ = float(std::count(cells.begin(), cells.end(), uint8_t(1)));
    }
    // The lines where one route's wall stood with road on both sides.
    open_ = shrunk(grown(open_));
    for (size_t c = 0; c < open_.size(); ++c) open_[c] &= ground_[c];
    openArea_ = float(std::count(open_.begin(), open_.end(), uint8_t(1)));
    inner_ = shrunk(open_);
    addWalls(routes);
    for (const DistrictRoute& route : routes) addRoads(route.spline);
}

void District::addRoads(const RouteSpline& spline) {
    const auto line = spline.splines.find("CENTRE");
    if (line == spline.splines.end()) return;
    const std::vector<SplinePoint>& points = line->second;
    const size_t count = pointsRaced(spline, points);
    RoadLine& drawn = roadLines_.emplace_back();
    for (size_t i = 0; i < count; ++i) {
        const float* p = points[i].position;
        drawn.push_back({p[0], p[1], p[2]});
    }
    // A loop's end meets its start (a drag strip's or a point-to-point's does not).
    if (count > 2 && spline.pointToPointFinish < 0) {
        const auto &first = drawn.front(), &last = drawn.back();
        if (std::hypot(first[0] - last[0], first[2] - last[2]) < kLoopGap) drawn.push_back(RoadLine::value_type(first));
    }
    for (size_t i = 0; i + 1 < count; ++i) {
        const float *a = points[i].position, *b = points[i + 1].position;
        const float x = b[0] - a[0], z = b[2] - a[2], length = std::sqrt(x * x + z * z);
        if (length < 1.0f || !open(a[0], a[2])) continue;
        roads_.push_back({{a[0], a[1], a[2]}, {x / length, 0, z / length}});
    }
}

bool District::blocksStreet(float x, float z, float low, float high) const {
    if (!streets_) return false;
    const std::optional<float> street = streets_(x, z);
    return street && low < *street + 450.0f && high > *street + 40.0f;
}

int District::column(float x) const {
    return int(std::floor((x - minX_) / kCell));
}

int District::row(float z) const {
    return int(std::floor((z - minZ_) / kCell));
}

bool District::cellIs(const Cells& cells, float x, float z) const {
    const int c = column(x), r = row(z);
    return c >= 0 && r >= 0 && c < columns_ && r < rows_ && cells[at(c, r)];
}

void District::markGround() {
    float maxX = -1e30f, maxZ = -1e30f;
    minX_ = minZ_ = 1e30f;
    for (const auto& v : collision_.vertices) {
        minX_ = std::min(minX_, v[0]);
        minZ_ = std::min(minZ_, v[2]);
        maxX = std::max(maxX, v[0]);
        maxZ = std::max(maxZ, v[2]);
    }
    minX_ -= 3 * kCell;  // a rim of empty cells
    minZ_ -= 3 * kCell;
    columns_ = column(maxX) + 4;
    rows_ = row(maxZ) + 4;
    ground_.assign(size_t(columns_) * size_t(rows_), 0);
    for (const CollisionTriangle& t : collision_.triangles) {
        const Point* p[3];
        for (int i = 0; i < 3; ++i) p[i] = &collision_.vertices[t.vertices[size_t(i)]];
        const auto [x0, x1] = std::minmax({(*p[0])[0], (*p[1])[0], (*p[2])[0]});
        const auto [z0, z1] = std::minmax({(*p[0])[2], (*p[1])[2], (*p[2])[2]});
        // Each side's distance, inside positive; a cell whose centre is
        // within half a cell of the triangle counts, so seams close.
        float side[3][3];
        bool flat = false;
        for (int i = 0; i < 3; ++i) {
            const Point &a = *p[i], &b = *p[(i + 1) % 3], &c = *p[(i + 2) % 3];
            float nx = -(b[2] - a[2]), nz = b[0] - a[0];
            const float length = std::sqrt(nx * nx + nz * nz);
            if (length < 1e-3f) {
                flat = true;
                break;
            }
            const float sign = nx * (c[0] - a[0]) + nz * (c[2] - a[2]) < 0 ? -1.0f : 1.0f;
            nx *= sign / length;
            nz *= sign / length;
            side[i][0] = nx;
            side[i][1] = nz;
            side[i][2] = -(nx * a[0] + nz * a[2]);
        }
        if (flat) continue;
        for (int r = row(z0); r <= row(z1); ++r) {
            const float z = minZ_ + (float(r) + 0.5f) * kCell;
            for (int c = column(x0); c <= column(x1); ++c) {
                const float x = minX_ + (float(c) + 0.5f) * kCell;
                bool in = true;
                for (const auto& s : side) in = in && s[0] * x + s[1] * z + s[2] >= -0.5f * kCell;
                if (in) ground_[at(c, r)] = 1;
            }
        }
    }
}

District::Cells District::reached(const DistrictRoute& route, std::vector<size_t>* order) const {
    // 0: closed, 1: ground not reached, 2: reached.
    Cells cells = ground_;
    const std::vector<CollisionEdge>& edges = route.collision.edges;
    for (size_t i = 0; i + 1 < edges.size(); ++i) {
        if (edges[i].endsChain()) continue;
        // A line of cells touching at least by their corners: steps between
        // neighbours by their sides (below) cannot cross it.
        int c = column(edges[i].point[0]), r = row(edges[i].point[2]);
        const int c1 = column(edges[i + 1].point[0]), r1 = row(edges[i + 1].point[2]);
        const int dc = std::abs(c1 - c), dr = -std::abs(r1 - r), sc = c < c1 ? 1 : -1, sr = r < r1 ? 1 : -1;
        for (int error = dc + dr;;) {
            if (c >= 0 && r >= 0 && c < columns_ && r < rows_) cells[at(c, r)] = 0;
            if (c == c1 && r == r1) break;
            const int twice = 2 * error;
            if (twice >= dr) {
                error += dr;
                c += sc;
            }
            if (twice <= dc) {
                error += dc;
                r += sr;
            }
        }
    }
    std::vector<size_t> next;
    const auto visit = [&](size_t cell) {
        if (cells[cell] != 1) return;
        cells[cell] = 2;
        next.push_back(cell);
    };
    for (const auto& [name, points] : route.spline.splines) {
        const size_t count = pointsRaced(route.spline, points);
        for (size_t i = 0; i < count; ++i) {
            const int c = column(points[i].position[0]), r = row(points[i].position[2]);
            if (c >= 0 && r >= 0 && c < columns_ && r < rows_) visit(at(c, r));
        }
    }
    for (size_t i = 0; i < next.size(); ++i) {  // (the rim is never ground: no cell here lies on the map's edge)
        const size_t cell = next[i];
        visit(cell - 1);
        visit(cell + 1);
        visit(cell - size_t(columns_));
        visit(cell + size_t(columns_));
    }
    for (uint8_t& cell : cells) cell = cell == 2;
    if (order) *order = std::move(next);
    return cells;
}

District::Reach District::reach(const DistrictRoute& first) const {
    std::vector<size_t> order;
    reached({collision_, first.spline}, &order);
    const Cells near = grown(open_);  // (a wall's own cells)
    Reach r;
    r.area = float(order.size());
    for (const size_t c : order) {
        if (near[c]) continue;
        if (r.outside == 0) {
            r.gapX = minX_ + (float(c % size_t(columns_)) + 0.5f) * kCell;
            r.gapZ = minZ_ + (float(c / size_t(columns_)) + 0.5f) * kCell;
        }
        r.outside += 1;
    }
    return r;
}

District::Cells District::grown(const Cells& cells) const {
    Cells out = cells;
    for (int r = 1; r + 1 < rows_; ++r) {
        for (int c = 1; c + 1 < columns_; ++c) {
            if (!cells[at(c, r)]) continue;
            for (int y = r - 1; y <= r + 1; ++y) {
                for (int x = c - 1; x <= c + 1; ++x) out[at(x, y)] = 1;
            }
        }
    }
    return out;
}

District::Cells District::shrunk(const Cells& cells) const {
    Cells out(cells.size(), 0);
    for (int r = 1; r + 1 < rows_; ++r) {
        for (int c = 1; c + 1 < columns_; ++c) {
            bool all = true;
            for (int y = r - 1; all && y <= r + 1; ++y) {
                for (int x = c - 1; all && x <= c + 1; ++x) all = cells[at(x, y)] != 0;
            }
            out[at(c, r)] = all;
        }
    }
    return out;
}

void District::addWalls(const std::vector<DistrictRoute>& routes) {
    collision_.edges.clear();
    // The triangles' index stays: the ground is the first route's. Its
    // edges are gone.
    collision_.index.edges.clear();
    for (CollisionQuadNode& node : collision_.index.nodes) node.firstEdge = node.edgeCount = 0;

    // The routes' walls, each once: many are the same in several.
    std::map<std::array<int, 4>, bool> seen;
    for (const DistrictRoute& route : routes) {
        const std::vector<CollisionEdge>& edges = route.collision.edges;
        for (size_t i = 0; i + 1 < edges.size(); ++i) {
            const CollisionEdge &a = edges[i], &b = edges[i + 1];
            if (a.endsChain()) continue;
            const std::array<int, 4> key = {int(std::lround(a.point[0])), int(std::lround(a.point[2])),
                                            int(std::lround(b.point[0])), int(std::lround(b.point[2]))};
            if (!seen.emplace(key, true).second) continue;
            addWall({a.point[0], a.point[1], a.point[2]}, {b.point[0], b.point[1], b.point[2]}, a.normal.data(),
                    a.surface);
        }
    }

    // Where the ground itself ends with no route's wall before the drop: the
    // sides of only one triangle.
    std::map<std::array<int, 6>, std::pair<int, std::array<uint32_t, 3>>> sides;
    for (const CollisionTriangle& t : collision_.triangles) {
        for (size_t i = 0; i < 3; ++i) {
            const uint32_t a = t.vertices[i], b = t.vertices[(i + 1) % 3], c = t.vertices[(i + 2) % 3];
            std::array<int, 3> p, q;
            for (size_t k = 0; k < 3; ++k) {
                p[k] = int(std::lround(collision_.vertices[a][k]));
                q[k] = int(std::lround(collision_.vertices[b][k]));
            }
            if (q < p) std::swap(p, q);
            auto& side = sides[{p[0], p[1], p[2], q[0], q[1], q[2]}];
            ++side.first;
            side.second = {a, b, c};
        }
    }
    for (const auto& [key, side] : sides) {
        if (side.first != 1) continue;
        const Point &a = collision_.vertices[side.second[0]], &b = collision_.vertices[side.second[1]],
                    &c = collision_.vertices[side.second[2]];
        float normal[3] = {-(b[2] - a[2]), 0, b[0] - a[0]};
        const float length = std::sqrt(normal[0] * normal[0] + normal[2] * normal[2]);
        if (length < 1.0f) continue;
        const float inwards = normal[0] * (c[0] - a[0]) + normal[2] * (c[2] - a[2]) < 0 ? -1.0f : 1.0f;
        for (float& n : normal) n *= inwards / length;
        addWall(a, b, normal, 0);
    }
}

void District::addWall(const Point& from, const Point& to, const float normal[3], uint8_t surface) {
    const float length = std::hypot(to[0] - from[0], to[2] - from[2]);
    const int pieces = std::max(1, int(std::lround(length / kPiece)));
    const auto wanted = [&](int piece) {
        const Point p = between(from, to, (float(piece) + 0.5f) / float(pieces));
        const auto openAt = [&](float before) { return open(p[0] + normal[0] * before, p[2] + normal[2] * before); };
        return std::any_of(std::begin(kBefore), std::end(kBefore), openAt) &&
               !std::all_of(std::begin(kBehind), std::end(kBehind), [&](float behind) { return openAt(-behind); });
    };
    for (int first = 0; first < pieces; ++first) {
        if (!wanted(first)) continue;
        int last = first + 1;
        while (last < pieces && wanted(last)) ++last;
        CollisionEdge edge;
        edge.surface = surface;
        const Point a = between(from, to, float(first) / float(pieces));
        // (Its end exactly: the next wall starts there.)
        const Point b = last == pieces ? to : between(from, to, float(last) / float(pieces));
        edge.point = {a[0], a[1], a[2], 1};
        edge.normal = {normal[0], normal[1], normal[2], 1};
        collision_.edges.push_back(edge);
        edge.point = {b[0], b[1], b[2], 1};
        edge.normal[3] = 0;  // the chain ends
        collision_.edges.push_back(edge);
        first = last;
    }
}

} // namespace assets
