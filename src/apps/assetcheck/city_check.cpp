#include "city_check.h"

#include "assets/track/city_layout.h"
#include "game/race/race_track.h"
#include "physics/collision_mesh.h"
#include "scene/city/city_ground.h"

#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

constexpr float kStep = 500.0f;    // cm between two places tried
constexpr float kClimb = 150.0f;   // the most the ground may rise or fall between them
constexpr float kBank = 1500.0f;   // how high a bank beside it may be
constexpr float kDrop = 20000.0f;  // how far down ground still counts

} // namespace

void checkCity(const std::string& installDir) {
    const assets::CityLayout layout = assets::readCityLayout();
    if (layout.districts.empty()) throw std::runtime_error("no city.toml");
    const auto districts = game::loadCityDistricts(installDir, layout, layout.districts[0].track, 0);
    std::vector<scene::CityGround::Part> parts;
    for (const auto& d : districts) parts.push_back({d.track, layout.find(d.track)->place, &d.district});
    const scene::CityGround ground(installDir, layout, parts);
    const physics::CollisionMesh mesh(ground.collision(), 2000.0f);

    float low[2] = {1e30f, 1e30f}, high[2] = {-1e30f, -1e30f};
    for (const auto& v : ground.collision().vertices) {
        low[0] = std::min(low[0], v[0]), high[0] = std::max(high[0], v[0]);
        low[1] = std::min(low[1], v[2]), high[1] = std::max(high[1], v[2]);
    }
    const int columns = int((high[0] - low[0]) / kStep) + 3, rows = int((high[1] - low[1]) / kStep) + 3;
    const auto place = [&](int c, int r) {
        return core::Vec3{low[0] + float(c - 1) * kStep, 0, low[1] + float(r - 1) * kStep};
    };
    constexpr float kNot = -1e30f;
    std::vector<float> reached(size_t(columns) * size_t(rows), kNot);
    const auto at = [&](int c, int r) -> float& { return reached[size_t(r) * size_t(columns) + size_t(c)]; };
    const auto& first = ground.roads().at(0).position;
    struct Cell {
        int c, r;
    };
    std::vector<Cell> next = {{int((first[0] - low[0]) / kStep + 1.5f), int((first[2] - low[1]) / kStep + 1.5f)}};
    at(next[0].c, next[0].r) = first[1];
    size_t gaps = 0;
    core::Vec3 gap{0, 0, 0};
    for (size_t n = 0; n < next.size(); ++n) {
        const auto [c, r] = next[n];
        core::Vec3 from = place(c, r);
        from.y = at(c, r) + 50.0f;
        for (const auto [dc, dr] : {Cell{1, 0}, Cell{-1, 0}, Cell{0, 1}, Cell{0, -1}}) {
            const int tc = c + dc, tr = r + dr;
            if (tc < 0 || tr < 0 || tc >= columns || tr >= rows || at(tc, tr) != kNot) continue;
            core::Vec3 to = place(tc, tr);
            float y = 0;
            // (Down a ledge is a way too: only no ground at all is a gap.)
            const bool there = mesh.groundHeight(to.x, to.z, from.y + kClimb, y, kDrop);
            const bool drop = there && y < from.y - kClimb - 50.0f;
            const float a[3] = {from.x, from.y, from.z}, b[3] = {to.x, there && !drop ? y + 50.0f : from.y, to.z};
            physics::RayHit hit;
            if (mesh.raycastWalls(a, b, hit)) continue;
            if (!there) {
                // (A bank too steep to climb is no gap.)
                if (mesh.groundHeight(to.x, to.z, from.y + kBank, y, kBank)) continue;
                if (gaps++ == 0) gap = to;
                continue;
            }
            at(tc, tr) = y;
            next.push_back({tc, tr});
        }
    }
    std::printf("the whole city: %.1f km2 reached, %zu places without ground or wall (e.g. %.0f, %.0f)\n",
                double(next.size()) * kStep * kStep * 1e-10, gaps, double(gap.x), double(gap.z));
    std::string missing;
    for (const auto& part : parts) {
        const core::Mat4 toWorld = ground.toWorld() * part.place;
        size_t found = 0;
        for (const auto& road : part.district->roads()) {
            const core::Vec3 p = toWorld.transformPoint({road.position[0], road.position[1], road.position[2]});
            const int c = int((p.x - low[0]) / kStep + 1.5f), r = int((p.z - low[1]) / kStep + 1.5f);
            found += at(c, r) != kNot;
        }
        std::printf("  %-22s %4zu of %4zu road points reached\n", part.track.c_str(), found,
                    part.district->roads().size());
        if (found * 10 < part.district->roads().size() * 9) missing += (missing.empty() ? "" : ", ") + part.track;
    }
    if (!missing.empty()) throw std::runtime_error("out of reach in the city: " + missing);
}
