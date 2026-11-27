#pragma once

// .d8m meshes. Format: docs/formats/d8m-mesh.md

#include <cstdint>
#include <string>
#include <vector>

namespace core {
class ByteReader;
}

namespace assets {

struct Bounds {
    float centre[3] = {};
    float radius = 0.0f;
    float min[3] = {};
    float max[3] = {};
};

// One element of a Direct3D 9 vertex declaration (D3DVERTEXELEMENT9).
struct VertexElement {
    enum Type : uint8_t { Float1 = 0, Float2 = 1, Float3 = 2, Float4 = 3, Color = 4 };
    enum Usage : uint8_t { Position = 0, Normal = 3, TexCoord = 5, ColorUsage = 10 };
    uint16_t offset = 0;
    uint8_t type = 0;
    uint8_t usage = 0;
    uint8_t usageIndex = 0;
};

enum class Primitive {
    TriangleStrip,  // with degenerate triangles joining the strips (most groups)
    TriangleList,
};

// One draw call: a slice of the mesh's index buffer drawn with one material.
struct D8mGroup {
    std::string material;  // group name = material name (mats\<name>.pmd)
    // The name field's first 4 bytes as a number: meshes in track .dlh files
    // store a material index (into the route's remap table) there instead.
    uint32_t materialIndex = 0;
    Primitive primitive = Primitive::TriangleStrip;
    uint32_t firstIndex = 0;  // offset into D8mMesh::indices
    uint32_t indexCount = 0;
    Bounds bounds;
    float lodMinSq = 0.0f;     // drawn from this squared distance ...
    float lodMaxSq = 0.0f;     // ... up to this one
    bool hasLodRange = false;  // false for layout B meshes
    // Bit 0: not drawn in the normal pass; bit 1: drawn into the projected
    // car shadow's silhouette (docs/formats/d8m-mesh.md).
    uint32_t flags = 0;
    std::vector<VertexElement> elements;
    uint32_t stride = 0;
    uint32_t vertexCount = 0;
    // Raw vertex bytes; indices of this group refer to these vertices.
    // In layout B meshes all groups share the same vertex data.
    std::vector<uint8_t> vertices;
};

struct D8mMesh {
    std::vector<uint16_t> indices;  // per group: a strip or a list, see D8mGroup::primitive
    std::vector<D8mGroup> groups;
    Bounds bounds;
};

// Indices as a plain triangle list with consistent winding: strips are
// unrolled (every second triangle flipped) and degenerate triangles dropped.
std::vector<uint16_t> triangleList(const uint16_t* indices, uint32_t count, Primitive primitive);

// A group's triangles, as above.
std::vector<uint16_t> triangleList(const D8mMesh& mesh, const D8mGroup& group);

// A group's vertex positions (x, y, z per vertex; empty without a Float3
// position element).
std::vector<float> groupPositions(const D8mGroup& group);

// Reads a Direct3D 9 vertex declaration of `count` 8-byte elements (as
// stored in .d8m and .d8g files). The end marker (stream 0xFF) is dropped.
std::vector<VertexElement> readVertexElements(core::ByteReader& r, uint32_t count);

// Reads a layout A mesh at the reader's position, leaving it after the mesh
// (layout A meshes are also embedded in .dlh nodes, docs/formats/track.md).
D8mMesh readD8mLayoutA(core::ByteReader& r);

// Parses a .d8m file (layout A or B). Throws core::ParseError on data that
// fits neither.
D8mMesh parseD8m(const std::vector<uint8_t>& data, const std::string& name);

} // namespace assets
