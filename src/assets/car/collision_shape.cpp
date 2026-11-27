#include "assets/car/collision_shape.h"

#include "core/byte_reader.h"

#include <algorithm>
#include <cfloat>
#include <cstdint>

namespace assets {

CollisionShape parseCollisionShape(const std::vector<uint8_t>& data, const std::string& name) {
    core::ByteReader r(data, name);
    return readCollisionShape(r, true);
}

CollisionShape readCollisionShape(core::ByteReader& r, bool tailOptional) {
    CollisionShape s;

    const uint32_t points = r.u32();
    if (uint64_t(points) * 16 > r.remaining()) r.fail("implausible point count");
    s.points.resize(points);
    s.minY = points ? FLT_MAX : 0.0f;
    for (auto& p : s.points) {
        for (float& f : p) f = r.f32();
        r.skip(4);  // w, 1
        s.minY = std::min(s.minY, p[1]);
    }

    const uint32_t triangles = r.u32();
    if (uint64_t(triangles) * 32 > r.remaining()) r.fail("implausible triangle count");
    s.triangles.resize(triangles);
    for (CollisionShapeTriangle& t : s.triangles) {
        for (uint32_t& i : t.vertices) {
            i = r.u32();
            if (i >= points) r.fail("point index out of range");
        }
        r.skip(4);  // not read by the game (0, or leftovers in the unused _collider files)
        for (float& f : t.normal) f = r.f32();
        r.skip(4);  // w
    }

    // The game reads on only if there is more: collidee boxes end here.
    if (tailOptional && r.atEnd()) return s;
    const uint32_t indices = r.u32();
    if (uint64_t(indices) * 4 > r.remaining()) r.fail("implausible index count");
    s.indices.resize(indices);
    for (uint32_t& i : s.indices) {
        i = r.u32();
        if (i >= triangles) r.fail("triangle index out of range");
    }
    const uint32_t nodes = r.u32();
    if (uint64_t(nodes) * 48 > r.remaining()) r.fail("implausible node count");
    s.nodes.resize(nodes);
    for (CollisionShapeNode& n : s.nodes) {
        for (float& f : n.centre) f = r.f32();
        r.skip(4);  // w
        n.radius = r.f32();
        r.skip(12);  // three floats, 0
        n.next = int32_t(r.u32());
        n.child = int32_t(r.u32());
        n.first = int32_t(r.u32());
        n.count = int32_t(r.u32());
        const auto inRange = [&](int32_t node) { return node == -1 || (node >= 0 && uint32_t(node) < nodes); };
        if (!inRange(n.next) || !inRange(n.child)) r.fail("node link out of range");
        if (n.first < 0 || n.count < 0 || uint64_t(n.first) + uint64_t(n.count) > indices) {
            r.fail("node triangle range out of range");
        }
    }
    return s;
}

} // namespace assets
