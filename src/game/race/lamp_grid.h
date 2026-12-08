#pragma once

// The track's lamps on a grid, for the cars' two projected shadows at night
// (docs/formats/effects.md, "Night shadows"): each cell keeps the two lamps
// nearest its centre, the car's cell gives the lamps its shadows fall from.

#include "core/math.h"

#include <utility>
#include <vector>

namespace game {

class LampGrid {
public:
    // `lamps`: the light nodes' world positions (cm), in load order (it
    // breaks ties). Fewer than two: no grid.
    explicit LampGrid(std::vector<core::Vec3> lamps = {});

    bool empty() const { return cells_.empty(); }
    // The nearest and second lamp (indices into lamps()) of the cell under
    // `position` (x, z), clamped to the grid; {-1, -1} with no grid.
    std::pair<int, int> lampsAt(const core::Vec3& position) const;
    const std::vector<core::Vec3>& lamps() const { return lamps_; }
    int columns() const { return nx_; }
    int rows() const { return nz_; }

private:
    std::vector<core::Vec3> lamps_;
    std::vector<std::pair<int, int>> cells_;  // nearest, second; row-major in z
    int nx_ = 0, nz_ = 0;
    float minX_ = 0, minZ_ = 0, spanX_ = 1, spanZ_ = 1;
};

} // namespace game
