#include "assets/track/track_files.h"

#include "core/byte_reader.h"

#include <algorithm>
#include <cstdint>

namespace assets {

TrackDefinition parseTdf(const std::vector<uint8_t>& data, const std::string& name) {
    core::ByteReader r(data, name);
    TrackDefinition t;
    t.name = r.fixedString(32);
    const uint32_t routeCount = r.u32();
    if (routeCount > 64) r.fail("implausible route count");
    for (uint32_t i = 0; i < routeCount; ++i) {
        TrackRoute route;
        route.world = r.fixedString(32);
        const uint32_t fileCount = r.u32();
        if (fileCount > 256) r.fail("implausible file count");
        for (uint32_t f = 0; f < fileCount; ++f) {
            TrackFileEntry e;
            e.conditions = r.u32();
            e.mask2 = r.u32();
            e.name = r.fixedString(32);
            route.files.push_back(std::move(e));
        }
        t.routes.push_back(std::move(route));
    }
    if (!r.atEnd()) r.fail("unexpected data after the last route");
    return t;
}

namespace {

std::vector<TrackTexture> readTextureDirectory(core::ByteReader& r) {
    const uint32_t count = r.u32();
    const uint32_t runCount = r.u32();
    r.skip(4);  // the runs' total size
    if (count > 4096 || runCount > 256) r.fail("implausible texture directory");

    // The directory uses ranges ("runs") of the pool, textures back to back
    // within each. A run's offset field is the gap from the end of the run
    // before it (the first run's: from the start of the pool).
    std::vector<TrackTexture> textures;
    uint32_t cursor = 0;
    for (uint32_t run = 0; run < runCount; ++run) {
        const uint32_t start = cursor + r.u32();
        uint32_t offset = start;
        const uint32_t runSize = r.u32();
        const uint32_t runTextures = r.u32();
        for (uint32_t i = 0; i < runTextures; ++i) {
            TrackTexture t;
            t.offset = offset;
            t.run = run;
            t.size = r.u32();
            const std::vector<uint8_t> header = r.bytes(t.header.size());
            std::copy(header.begin(), header.end(), t.header.begin());
            offset += t.size;
            textures.push_back(t);
        }
        if (offset - start != runSize) r.fail("texture sizes do not add up to the run size");
        cursor = offset;
    }
    if (textures.size() != count) r.fail("texture count does not match the runs");
    return textures;
}

} // namespace

std::vector<TrackTexture> parseTrackTextures(const std::vector<uint8_t>& data, const std::string& name) {
    core::ByteReader r(data, name);
    return readTextureDirectory(r);
}

std::vector<ShadowSet> parseShadowSets(const std::vector<uint8_t>& d8w, size_t instanceCount, const std::string& name) {
    core::ByteReader r(d8w, name);
    readTextureDirectory(r);
    const uint32_t count = r.u32();
    if (count > 16) r.fail("implausible shadow set count");
    std::vector<ShadowSet> sets(count);
    for (ShadowSet& s : sets) {
        s.name = r.fixedString(32);
        s.shadowMaps.resize(instanceCount);
        for (int32_t& index : s.shadowMaps) index = r.i32();
    }
    return sets;
}

TrackMaterials parseTrackMaterials(const std::vector<uint8_t>& data, const std::string& name) {
    core::ByteReader r(data, name);
    TrackMaterials out;
    const uint32_t count = r.u32();
    if (count > 65536) r.fail("implausible material count");
    out.materials.resize(count);
    for (TrackMaterial& m : out.materials) {
        m.program = r.u32();
        const uint32_t propertyCount = r.u32();
        if (propertyCount > 64) r.fail("implausible property count");
        for (uint32_t p = 0; p < propertyCount; ++p) {
            const uint32_t size = r.u32();
            if (size > 4096) r.fail("implausible property size");
            m.properties.push_back(r.bytes(size));
        }
        const uint32_t textureCount = r.u32();
        if (textureCount > 16) r.fail("implausible texture count");
        for (uint32_t t = 0; t < textureCount; ++t) m.textures.push_back(r.i32());
    }
    const uint32_t remapCount = r.u32();
    if (remapCount > 65536) r.fail("implausible remap count");
    for (uint32_t i = 0; i < remapCount; ++i) out.remap.push_back(r.i32());
    if (!r.atEnd()) r.fail("unexpected data after the remap table");
    return out;
}

namespace {

DlhPlacement readPlacement(core::ByteReader& r, size_t nodeCount, int depth) {
    if (depth > 64) r.fail("hierarchy too deep");
    DlhPlacement p;
    for (float& f : p.matrix) f = r.f32();
    p.node = r.u32();
    if (p.node >= nodeCount) r.fail("node index out of range");
    const uint32_t children = r.u32();
    if (uint64_t(children) * 72 > r.remaining()) r.fail("implausible child count");  // 72 bytes per placement at least
    for (uint32_t i = 0; i < children; ++i) p.children.push_back(readPlacement(r, nodeCount, depth + 1));
    return p;
}

} // namespace

DlhFile parseDlh(const std::vector<uint8_t>& data, const std::string& name) {
    core::ByteReader r(data, name);
    DlhFile file;
    const uint32_t count = r.u32();
    if (count > 65536) r.fail("implausible node count");
    for (uint32_t i = 0; i < count; ++i) {
        DlhNode n;
        n.type = r.u32();
        n.name = r.fixedString(32);
        // Type-specific fields.
        switch (n.type) {
            case DlhNode::Mesh:
                n.mesh = readD8mLayoutA(r);
                break;
            case DlhNode::Group:
                break;
            case DlhNode::Light: {
                const uint32_t kind = r.u32();
                n.data = r.bytes(kind == 2 ? 24 : (kind == 1 || kind == 3) ? 16 : 0);
                break;
            }
            case DlhNode::EffectRef:
                n.data = r.bytes(32);
                break;
            case DlhNode::Marker: {
                // (x, y, z, w) points, w always 1.
                DlhMarker& m = n.marker;
                m.kind = r.u32();
                const auto point = [&r](float out[3]) {
                    for (int c = 0; c < 3; ++c) out[c] = r.f32();
                    r.skip(4);
                };
                if (m.kind == DlhMarker::Box) {
                    point(m.min);
                    point(m.max);
                } else if (m.kind == DlhMarker::Sphere) {
                    point(m.centre);
                    m.radius = r.f32();
                }
                break;
            }
            case DlhNode::Spline: {
                // A spline: closed flag, knot count, 3 points (x, y, z, 1) per knot.
                n.closed = r.u32() != 0;
                const uint32_t knots = r.u32();
                if (uint64_t(knots) * 48 > r.remaining()) r.fail("implausible knot count");
                n.knots.resize(knots);
                for (auto& k : n.knots) {
                    for (int p = 0; p < 3; ++p) {
                        for (int c = 0; c < 3; ++c) k[size_t(p * 3 + c)] = r.f32();
                        r.skip(4);  // w, always 1
                    }
                }
                break;
            }
            default:
                r.fail("unknown node type " + std::to_string(n.type));
        }
        // Common trailer: flags, a collision mesh per bit 0 and
        // 1 (an .ocd's layout), then a text block.
        const uint32_t flags = r.u32();
        if (flags & 1) n.collider = readCollisionShape(r, false);
        if (flags & 2) n.collidee = readCollisionShape(r, false);
        const uint32_t size = r.u32();
        const std::vector<uint8_t> text = r.bytes(size);
        n.properties.assign(text.begin(), std::find(text.begin(), text.end(), uint8_t(0)));
        file.nodes.push_back(std::move(n));
    }
    const uint32_t roots = r.u32();
    if (uint64_t(roots) * 72 > r.remaining()) r.fail("implausible root count");  // nodes may be placed many times
    for (uint32_t i = 0; i < roots; ++i) file.roots.push_back(readPlacement(r, count, 0));
    if (!r.atEnd()) r.fail("unexpected data after the hierarchy");
    return file;
}

std::vector<LayerObject> parseD8g(const std::vector<uint8_t>& data, const std::string& name) {
    core::ByteReader r(data, name);
    std::vector<LayerObject> objects;
    const uint32_t sectionCount = r.u32();
    for (uint32_t s = 0; s < sectionCount; ++s) {
        // Section kind: 1 triangle list, 2 triangle strip, 3 no index buffer.
        const uint32_t kind = r.u32();
        if (kind < 1 || kind > 3) r.fail("unknown section kind " + std::to_string(kind));
        const uint32_t count = r.u32();
        for (uint32_t i = 0; i < count; ++i) {
            LayerObject o;
            o.primitive = kind == 1 ? Primitive::TriangleList : Primitive::TriangleStrip;
            o.indexed = kind != 3;
            o.material = r.u32();
            for (float& f : o.sphere) f = r.f32();
            for (float& f : o.ranges) f = r.f32();
            const uint32_t elementCount = r.u32();
            if (elementCount > 32) r.fail("implausible vertex declaration");
            o.elements = readVertexElements(r, elementCount);
            o.stride = r.u32();
            o.vertexCount = r.u32();
            o.vertices = r.bytes(size_t(o.stride) * o.vertexCount);
            if (o.indexed) {
                const uint32_t indexCount = r.u32();
                o.indices.resize(indexCount);
                for (uint16_t& index : o.indices) index = r.u16();
            }
            const uint32_t instanceCount = r.u32();
            o.instances.resize(instanceCount);
            for (auto& m : o.instances) {
                for (float& f : m) f = r.f32();
            }
            objects.push_back(std::move(o));
        }
    }
    if (!r.atEnd()) r.fail("unexpected data after the last section");
    return objects;
}

} // namespace assets
