#include "scene/track/roadside_pieces.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>

namespace scene {

bool RoadsidePiece::holds(const RoadsidePiece& other) const {
    const float beside = 100.0f;  // cm
    const core::Vec3 middle = (other.min + other.max) * 0.5f;
    return middle.x > min.x - beside && middle.x < max.x + beside && middle.y > min.y - beside &&
           middle.y < max.y + beside && middle.z > min.z - beside && middle.z < max.z + beside;
}

std::vector<RoadsidePiece> roadsidePieces(const std::vector<gfx::Vertex>& vertices,
                                          const std::vector<uint16_t>& indices, size_t corners, const core::Mat4& model,
                                          const assets::District& district) {
    // Vertices at one place count as one: meshes split them at every seam.
    std::vector<core::Vec3> places(vertices.size());
    std::vector<size_t> joined(vertices.size());
    std::iota(joined.begin(), joined.end(), size_t(0));
    std::map<std::array<int, 3>, size_t> byPlace;
    const auto whole = [](const core::Vec3& v) {
        return std::array<int, 3>{int(std::lround(v.x)), int(std::lround(v.y)), int(std::lround(v.z))};
    };
    for (size_t i = 0; i < vertices.size(); ++i) {
        const float* p = vertices[i].position;
        places[i] = model.transformPoint({p[0], p[1], p[2]});
        joined[i] = byPlace.emplace(whole(places[i]), i).first->second;
    }
    const auto root = [&](size_t i) {
        while (joined[i] != i) i = joined[i] = joined[joined[i]];
        return i;
    };
    for (size_t i = 0; i + corners <= indices.size(); i += corners) {
        for (size_t k = 1; k < corners; ++k) joined[root(indices[i + k])] = root(indices[i]);
    }

    std::vector<RoadsidePiece> pieces;
    std::map<size_t, size_t> pieceOf;  // by root
    for (size_t i = 0; i + corners <= indices.size(); i += corners) {
        const size_t n = pieceOf.emplace(root(indices[i]), pieces.size()).first->second;
        if (n == pieces.size()) pieces.emplace_back();
        RoadsidePiece& piece = pieces[n];
        RoadsidePiece::Face face;
        face.first = i;
        std::array<std::array<int, 3>, 3> at{};
        core::Vec3 middle{0, 0, 0};
        for (size_t k = 0; k < corners; ++k) {
            const core::Vec3& p = places[indices[i + k]];
            at[k] = whole(p);
            middle = middle + p * (1.0f / float(corners));
            piece.min = {std::min(piece.min.x, p.x), std::min(piece.min.y, p.y), std::min(piece.min.z, p.z)};
            piece.max = {std::max(piece.max.x, p.x), std::max(piece.max.y, p.y), std::max(piece.max.z, p.z)};
        }
        std::sort(at.begin(), at.begin() + std::ptrdiff_t(corners));
        for (size_t k = 0; k < 9; ++k) face.corners[k] = at[k / 3][k % 3];
        face.inTheWay = district.inTheWay(middle.x, middle.z);
        piece.inTheWay = piece.inTheWay || face.inTheWay;
        piece.faces.push_back(face);
    }
    return pieces;
}

} // namespace scene
