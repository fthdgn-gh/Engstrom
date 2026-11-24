#include "assets/graphics/d8m_mesh.h"

#include "core/byte_reader.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace assets {

namespace {

Bounds readBounds(core::ByteReader& r) {
    Bounds b;
    for (float& v : b.centre) v = r.f32();
    r.skip(4);  // the sphere centre's w, always 1.0
    b.radius = r.f32();
    for (float& v : b.min) v = r.f32();
    for (float& v : b.max) v = r.f32();
    return b;
}

// Returns the 32-bit field after the index count: the primitive type in
// layout A (0 strip, 1 list); in layout B its meaning is still open.
uint32_t readGroupHeader(core::ByteReader& r, D8mGroup& g) {
    const std::vector<uint8_t> name = r.bytes(36);
    g.material.assign(reinterpret_cast<const char*>(name.data()),
                      std::find(name.begin(), name.end(), uint8_t(0)) - name.begin());
    g.materialIndex = uint32_t(name[0]) | uint32_t(name[1]) << 8 | uint32_t(name[2]) << 16 | uint32_t(name[3]) << 24;
    g.indexCount = r.u32();
    const uint32_t field = r.u32();
    g.bounds = readBounds(r);
    return field;
}

// Layout B is recognised by the bounds block at the start: its sphere w
// (offset 12) is 1.0 and the first word is too large to be an index count.
bool looksLikeLayoutB(const std::vector<uint8_t>& data) {
    if (data.size() < 48) return false;
    float w;
    std::memcpy(&w, data.data() + 12, 4);
    const uint32_t firstWord =
        uint32_t(data[0]) | (uint32_t(data[1]) << 8) | (uint32_t(data[2]) << 16) | (uint32_t(data[3]) << 24);
    return w == 1.0f && 4 + uint64_t(firstWord) * 2 > data.size();
}

void readIndices(core::ByteReader& r, std::vector<uint16_t>& out) {
    const uint32_t count = r.u32();
    if (uint64_t(count) * 2 > r.remaining()) r.fail("index count larger than the file");
    out.resize(count);
    for (uint16_t& i : out) i = r.u16();
}

D8mMesh parseLayoutA(core::ByteReader& r) {
    D8mMesh mesh = readD8mLayoutA(r);
    if (!r.atEnd()) r.fail("unexpected data after the mesh");
    return mesh;
}

D8mMesh parseLayoutB(core::ByteReader& r) {
    D8mMesh mesh;
    mesh.bounds = readBounds(r);
    const uint32_t vertexCount = r.u32();
    const std::vector<uint8_t> vertices = r.bytes(size_t(vertexCount) * 36);
    readIndices(r, mesh.indices);
    const uint32_t groupCount = r.u32();
    if (groupCount > 1000) r.fail("implausible group count");

    // Fixed 36-byte vertex: position, normal, colour, texcoord.
    const std::vector<VertexElement> layout = {
        {0, VertexElement::Float3, VertexElement::Position, 0},
        {12, VertexElement::Float3, VertexElement::Normal, 0},
        {24, VertexElement::Color, VertexElement::ColorUsage, 0},
        {28, VertexElement::Float2, VertexElement::TexCoord, 0},
    };
    uint32_t firstIndex = 0;
    for (uint32_t i = 0; i < groupCount; ++i) {
        D8mGroup g;
        readGroupHeader(r, g);  // field after the index count: open (maybe a base vertex)
        g.primitive = Primitive::TriangleStrip;
        r.skip(8);  // two floats, meaning unknown (not LOD ranges in this layout)
        g.elements = layout;
        g.stride = 36;
        g.vertexCount = vertexCount;
        g.vertices = vertices;
        g.firstIndex = firstIndex;
        firstIndex += g.indexCount;
        mesh.groups.push_back(std::move(g));
    }
    if (!r.atEnd()) r.fail("unexpected data after the mesh");
    return mesh;
}

} // namespace

D8mMesh readD8mLayoutA(core::ByteReader& r) {
    D8mMesh mesh;
    readIndices(r, mesh.indices);
    const uint32_t groupCount = r.u32();
    if (groupCount > 1000) r.fail("implausible group count");

    uint32_t firstIndex = 0;
    for (uint32_t i = 0; i < groupCount; ++i) {
        D8mGroup g;
        const uint32_t primitive = readGroupHeader(r, g);
        if (primitive > 1) r.fail("unknown primitive type " + std::to_string(primitive));
        g.primitive = primitive == 1 ? Primitive::TriangleList : Primitive::TriangleStrip;
        g.lodMinSq = r.f32();
        g.lodMaxSq = r.f32();
        g.hasLodRange = true;
        r.skip(4);  // flags, always 0 so far
        const uint32_t elementCount = r.u32();
        if (elementCount > 16) r.fail("implausible vertex declaration");
        g.elements = readVertexElements(r, elementCount);
        g.stride = r.u32();
        g.vertexCount = r.u32();
        g.vertices = r.bytes(size_t(g.stride) * g.vertexCount);
        g.firstIndex = firstIndex;
        firstIndex += g.indexCount;
        mesh.groups.push_back(std::move(g));
    }
    if (firstIndex != mesh.indices.size()) r.fail("group index counts do not add up");
    mesh.bounds = readBounds(r);
    return mesh;
}

std::vector<uint16_t> triangleList(const uint16_t* idx, uint32_t count, Primitive primitive) {
    std::vector<uint16_t> out;
    if (primitive == Primitive::TriangleList) {
        out.assign(idx, idx + count - count % 3);
        return out;
    }
    out.reserve(size_t(count) * 3);
    for (uint32_t i = 0; i + 2 < count; ++i) {
        uint16_t a = idx[i], b = idx[i + 1], c = idx[i + 2];
        if (a == b || b == c || a == c) continue;  // degenerate: joins two strips
        if (i % 2 == 1) std::swap(a, b);           // strips alternate winding
        out.insert(out.end(), {a, b, c});
    }
    return out;
}

std::vector<uint16_t> triangleList(const D8mMesh& mesh, const D8mGroup& group) {
    return triangleList(mesh.indices.data() + group.firstIndex, group.indexCount, group.primitive);
}

std::vector<VertexElement> readVertexElements(core::ByteReader& r, uint32_t count) {
    std::vector<VertexElement> elements;
    for (uint32_t e = 0; e < count; ++e) {
        const uint16_t stream = r.u16();
        VertexElement el;
        el.offset = r.u16();
        el.type = r.u8();
        r.skip(1);  // method
        el.usage = r.u8();
        el.usageIndex = r.u8();
        if (stream != 0xFF) elements.push_back(el);  // 0xFF ends the declaration
    }
    return elements;
}

D8mMesh parseD8m(const std::vector<uint8_t>& data, const std::string& name) {
    core::ByteReader r(data, name);
    return looksLikeLayoutB(data) ? parseLayoutB(r) : parseLayoutA(r);
}

std::vector<float> groupPositions(const D8mGroup& group) {
    std::vector<float> out;
    for (const VertexElement& e : group.elements) {
        if (e.usage != VertexElement::Position || e.type != VertexElement::Float3) continue;
        out.resize(size_t(group.vertexCount) * 3);
        for (uint32_t i = 0; i < group.vertexCount; ++i) {
            const size_t at = size_t(i) * group.stride + e.offset;
            if (at + 12 > group.vertices.size()) {
                out.resize(size_t(i) * 3);
                break;
            }
            std::memcpy(&out[size_t(i) * 3], group.vertices.data() + at, 12);
        }
        break;
    }
    return out;
}

} // namespace assets
