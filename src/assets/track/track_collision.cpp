#include "assets/track/track_collision.h"

#include "core/byte_reader.h"

#include <cstdint>

namespace assets {

namespace {

// Byte arrays are padded so the next field starts on 4 bytes, as the
// reader skips 3 - ((count - 1) & 3) bytes.
void skipPadding(core::ByteReader& r, uint32_t count) {
    if (count) r.skip(3 - ((count - 1) & 3));
}

// One node and, for an inner node, its four children after it (the file
// keeps the tree in pre-order): an inner node is 32 bytes (flags, four
// child slots the game fills when it links the tree, split x, split z, one
// unused word); a leaf is 20 bytes (flags, triangle count, a slot, edge
// count, a slot) then its triangle and edge indices.
uint32_t readQuadNode(core::ByteReader& r, CollisionIndex& index, const TrackCollision& c, int depth) {
    if (depth > 64) r.fail("quadtree too deep");
    const uint32_t at = uint32_t(index.nodes.size());
    index.nodes.emplace_back();
    const uint32_t flags = r.u32();
    if (flags & 1) {
        const uint32_t triangles = r.u32();
        r.skip(4);
        const uint32_t edges = r.u32();
        r.skip(4);
        if ((uint64_t(triangles) + edges) * 4 > r.remaining()) r.fail("implausible quadtree leaf");
        CollisionQuadNode& node = index.nodes[at];
        node.leaf = true;
        node.firstTriangle = uint32_t(index.triangles.size());
        node.triangleCount = triangles;
        for (uint32_t i = 0; i < triangles; ++i) {
            const uint32_t t = r.u32();
            if (t >= c.triangles.size()) r.fail("quadtree triangle out of range");
            index.triangles.push_back(t);
        }
        node.firstEdge = uint32_t(index.edges.size());
        node.edgeCount = edges;
        for (uint32_t i = 0; i < edges; ++i) {
            const uint32_t e = r.u32();
            if (e >= c.edges.size()) r.fail("quadtree edge out of range");
            index.edges.push_back(e);
        }
        return at;
    }
    r.skip(16);
    const float splitX = r.f32(), splitZ = r.f32();
    r.skip(4);
    index.nodes[at].splitX = splitX;
    index.nodes[at].splitZ = splitZ;
    for (int i = 0; i < 4; ++i) {
        const uint32_t child = readQuadNode(r, index, c, depth + 1);
        index.nodes[at].children[size_t(i)] = child;
    }
    return at;
}

} // namespace

TrackCollision parseTrackCollision(const std::vector<uint8_t>& data, const std::string& name) {
    core::ByteReader r(data, name);
    TrackCollision c;

    const uint32_t surfaces = r.u32();
    if (surfaces > 256) r.fail("implausible surface count");
    c.surfaces.resize(surfaces);
    for (CollisionSurface& s : c.surfaces) {
        s.type = r.u32();
        s.mu = r.f32();
        s.restitution = r.f32();
        s.unknown = r.f32();
        s.low = r.f32();
        s.high = r.f32();
    }

    const uint32_t vertices = r.u32();
    if (uint64_t(vertices) * 16 > r.remaining()) r.fail("implausible vertex count");
    c.vertices.resize(vertices);
    for (auto& v : c.vertices) {
        for (float& f : v) f = r.f32();
        r.skip(4);  // w, always 1
    }

    const uint32_t triangles = r.u32();
    if (uint64_t(triangles) * 29 > r.remaining()) r.fail("implausible triangle count");
    c.triangles.resize(triangles);
    for (CollisionTriangle& t : c.triangles) {
        for (uint32_t& i : t.vertices) {
            i = r.u32();
            if (i >= vertices) r.fail("vertex index out of range");
        }
        for (float& f : t.normal) f = r.f32();
        r.skip(4);  // w, always 0 (a direction)
    }
    for (CollisionTriangle& t : c.triangles) t.surface = uint8_t(r.u8() & 0x7f);
    skipPadding(r, triangles);

    const uint32_t edges = r.u32();
    if (uint64_t(edges) * 33 > r.remaining()) r.fail("implausible edge count");
    c.edges.resize(edges);
    for (CollisionEdge& e : c.edges) {
        for (float& f : e.point) f = r.f32();
        for (float& f : e.normal) f = r.f32();
    }
    for (CollisionEdge& e : c.edges) e.surface = uint8_t(r.u8() & 0x7f);
    skipPadding(r, edges);

    // The spatial index: the root's extent (min x, z, max x, z), the size of
    // the node block, then the nodes. A file without it keeps an empty index.
    if (r.remaining() == 0) return c;
    c.index.minX = r.f32();
    c.index.minZ = r.f32();
    c.index.maxX = r.f32();
    c.index.maxZ = r.f32();
    const uint32_t size = r.u32();
    if (size > r.remaining()) r.fail("quadtree larger than the file");
    const size_t before = r.remaining();
    readQuadNode(r, c.index, c, 0);
    if (before - r.remaining() != size) r.fail("quadtree size does not match its nodes");
    return c;
}

} // namespace assets
