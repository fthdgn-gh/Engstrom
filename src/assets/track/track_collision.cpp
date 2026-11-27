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
    return c;
}

} // namespace assets
