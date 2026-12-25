#pragma once

// Free roam (docs/port/free-roam.md): the boards of glowing arrows that show
// a race its way, to leave them out. A layer draws a board as many things (the
// arrows, its frame, posts, foot, name and sponsors), so they are found by
// standing together.

#include "scene/track/roadside_pieces.h"

#include <cstdint>
#include <set>
#include <vector>

namespace scene {

class ArrowBoards {
public:
    struct Thing {  // a piece of the layer and what it is made of
        uint32_t material = 0;
        core::Vec3 min, max;
    };
    ArrowBoards() = default;
    // `things`: all of one layer's; `arrows`: the arrows' materials.
    ArrowBoards(const std::vector<Thing>& things, const std::set<uint32_t>& arrows);

    size_t count() const { return boards_.size(); }
    // Whether a thing is part of a board, not just near one as a barrier is.
    bool holds(uint32_t material, const core::Vec3& min, const core::Vec3& max) const;

private:
    struct Board {
        core::Vec3 min, max;     // the arrows' box, grown to the whole board
        float arrowsBottom = 0;  // under it: the posts and the foot, and the barriers before them
    };
    const Board* at(const core::Vec3& place) const;

    std::vector<Board> boards_;
    // The materials only boards are made of, gone wherever they are (a long
    // trailer's far wheels), and those mostly theirs, gone from the boards.
    std::set<uint32_t> always_, parts_;
};

} // namespace scene
