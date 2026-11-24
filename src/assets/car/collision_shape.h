#pragma once

// An object's collision mesh (.ocd, in the car archives: mesh\<car>_chass_shad.ocd
// is a car's hull, mesh\<car>_chass_collidee.ocd the box other cars hit).
// Format: docs/formats/car-dynamics.md, "Collision meshes".
//
// Units: centimetres, in the object's model space.

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace core {
class ByteReader;
}

namespace assets {

struct CollisionShapeTriangle {
    std::array<uint32_t, 3> vertices{};
    std::array<float, 3> normal{};  // unit, outwards
};

// A node of the bounding-sphere tree over the triangles. Node 0 is the root.
struct CollisionShapeNode {
    std::array<float, 3> centre{};
    float radius = 0;
    int32_t next = -1;   // the next sibling, -1 for none
    int32_t child = -1;  // the first child, -1 for a leaf
    int32_t first = 0;   // a leaf's first entry in CollisionShape::indices
    int32_t count = 0;   // a leaf's triangle count (0 for inner nodes)
};

struct CollisionShape {
    std::vector<std::array<float, 3>> points;
    std::vector<CollisionShapeTriangle> triangles;
    std::vector<uint32_t> indices;          // triangle indices, listed by the leaves
    std::vector<CollisionShapeNode> nodes;  // empty for collidee boxes
    float minY = 0;                         // the lowest point's y

    bool empty() const { return triangles.empty(); }
};

// Throws core::ParseError on a malformed file.
CollisionShape parseCollisionShape(const std::vector<uint8_t>& data, const std::string& name);

// One mesh read from a stream (the same layout): `tailOptional`
// lets it end after the triangles at the end of the stream (.ocd files);
// inside a .dlh node the index list and the tree always follow.
CollisionShape readCollisionShape(core::ByteReader& r, bool tailOptional);

} // namespace assets
