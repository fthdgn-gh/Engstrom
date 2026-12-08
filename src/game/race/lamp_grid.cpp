#include "game/race/lamp_grid.h"

#include <algorithm>
#include <cfloat>
#include <cmath>

namespace game {

namespace {

constexpr float kSmallestCell = 2000.0f;  // the lamps' spacing is floored at 20 m
constexpr float kReach = 5000.0f;         // a lamp competes for cells within 50 m

// The build's float-to-int conversions. The game's round by the loading
// thread's mode, taken here as round to nearest (open: chop would make
// some grids a column smaller).
int convert(float v) {
    return int(std::nearbyint(v));
}

float flatDistance(float x0, float z0, float x1, float z1) {
    return std::sqrt((x1 - x0) * (x1 - x0) + (z1 - z0) * (z1 - z0));
}

} // namespace

LampGrid::LampGrid(std::vector<core::Vec3> lamps) : lamps_(std::move(lamps)) {
    const size_t n = lamps_.size();
    if (n < 2) return;
    float maxX = -FLT_MAX, maxZ = -FLT_MAX, spacing = FLT_MAX;
    minX_ = minZ_ = FLT_MAX;
    for (size_t i = 0; i < n; ++i) {
        const core::Vec3& a = lamps_[i];
        minX_ = std::min(minX_, a.x), maxX = std::max(maxX, a.x);
        minZ_ = std::min(minZ_, a.z), maxZ = std::max(maxZ, a.z);
        for (size_t j = i + 1; j < n; ++j)
            spacing = std::min(spacing, flatDistance(a.x, a.z, lamps_[j].x, lamps_[j].z));
    }
    const float perCm = 1.0f / (std::max(spacing, kSmallestCell) * 0.5f);
    // (The game has no guard against a zero span or count; shipped tracks
    // never come near.)
    spanX_ = std::max(maxX - minX_, 1.0f);
    spanZ_ = std::max(maxZ - minZ_, 1.0f);
    nx_ = std::max(convert(spanX_ * perCm), 1);
    nz_ = std::max(convert(spanZ_ * perCm), 1);
    const int reach = int(std::ceil(double(perCm) * double(kReach)));

    // Every cell starts as (lamp 0, lamp 1), both unreached; a cell only lamp
    // 0 reaches ends as (0, 0).
    cells_.assign(size_t(nx_) * size_t(nz_), {0, 1});
    std::vector<float> nearest(cells_.size(), FLT_MAX), second(cells_.size(), FLT_MAX);
    for (size_t k = 0; k < n; ++k) {
        const core::Vec3& p = lamps_[k];
        const int ix = convert((p.x - minX_) * float(nx_) / spanX_ - 0.5f);
        const int iz = convert((p.z - minZ_) * float(nz_) / spanZ_ - 0.5f);
        const int i0 = std::max(ix - reach, 0), i1 = std::min(ix + reach + 1, nx_);
        const int j0 = std::max(iz - reach, 0), j1 = std::min(iz + reach + 1, nz_);
        for (int j = j0; j < j1; ++j) {
            const float cz = (float(j) + 0.5f) * spanZ_ / float(nz_) + minZ_;
            for (int i = i0; i < i1; ++i) {
                const float cx = (float(i) + 0.5f) * spanX_ / float(nx_) + minX_;
                const float d = flatDistance(p.x, p.z, cx, cz);
                const size_t c = size_t(j) * size_t(nx_) + size_t(i);
                if (!(d < second[c])) continue;  // ties: the earlier lamp stays
                if (d < nearest[c]) {
                    second[c] = nearest[c], cells_[c].second = cells_[c].first;
                    nearest[c] = d, cells_[c].first = int(k);
                } else {
                    second[c] = d, cells_[c].second = int(k);
                }
            }
        }
    }
}

std::pair<int, int> LampGrid::lampsAt(const core::Vec3& position) const {
    if (cells_.empty()) return {-1, -1};
    const int i = std::clamp(int(std::trunc((position.x - minX_) * float(nx_) / spanX_)), 0, nx_ - 1);
    const int j = std::clamp(int(std::trunc((position.z - minZ_) * float(nz_) / spanZ_)), 0, nz_ - 1);
    return cells_[size_t(j) * size_t(nx_) + size_t(i)];
}

} // namespace game
