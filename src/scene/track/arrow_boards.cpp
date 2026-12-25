#include "scene/track/arrow_boards.h"

#include <map>

namespace scene {

namespace {

// From the arrows to the board's edges, cm.
constexpr float kBeside = 250.0f, kBelow = 500.0f, kAbove = 300.0f;
// A material is the boards' own when this much of a layer's stands in them,
// and a part of theirs from this much. (Barriers are in neither on any track.)
constexpr float kOwn = 0.8f, kMostly = 0.5f;

} // namespace

ArrowBoards::ArrowBoards(const std::vector<Thing>& things, const std::set<uint32_t>& arrows) {
    for (const Thing& t : things) {
        if (!arrows.count(t.material)) continue;
        boards_.push_back({{t.min.x - kBeside, t.min.y - kBelow, t.min.z - kBeside},
                           {t.max.x + kBeside, t.max.y + kAbove, t.max.z + kBeside},
                           t.min.y});
    }
    if (boards_.empty()) return;
    std::map<uint32_t, std::pair<int, int>> counts;  // in a board, in all
    for (const Thing& t : things) {
        auto& [in, all] = counts[t.material];
        ++all;
        if (at((t.min + t.max) * 0.5f)) ++in;
    }
    for (const auto& [material, n] : counts) {
        const float share = float(n.first) / float(n.second);
        if (share >= kMostly) parts_.insert(material);
        if (share >= kOwn) always_.insert(material);
    }
}

const ArrowBoards::Board* ArrowBoards::at(const core::Vec3& p) const {
    for (const Board& b : boards_) {
        if (p.x > b.min.x && p.x < b.max.x && p.y > b.min.y && p.y < b.max.y && p.z > b.min.z && p.z < b.max.z)
            return &b;
    }
    return nullptr;
}

bool ArrowBoards::holds(uint32_t material, const core::Vec3& min, const core::Vec3& max) const {
    if (always_.count(material)) return true;
    const core::Vec3 middle = (min + max) * 0.5f;
    const Board* board = at(middle);
    return board && (parts_.count(material) || middle.y > board->arrowsBottom);
}

} // namespace scene
