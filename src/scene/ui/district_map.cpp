#include "scene/ui/district_map.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace scene {

namespace {

// The ribbons: a road's width, but on a large district no thinner than this
// part of its size, or they would be hairlines; and their dark edge.
constexpr float kRoadHalf = 1000.0f, kThinnest = 0.0035f, kEdge = 1.7f;
// The car's arrow, of the screen's height.
constexpr float kArrow = 0.03f;
constexpr float kShade[4] = {0.0f, 0.0f, 0.04f, 0.55f};

gfx::Vertex place(float x, float z) {
    gfx::Vertex v{};
    v.position[0] = x;
    v.position[2] = z;
    v.normal[1] = 1;
    for (uint8_t& c : v.colour) c = 255;
    return v;
}

} // namespace

void roadRibbons(const RoadLines& roads, float half, std::vector<gfx::Vertex>& vertices,
                 std::vector<uint16_t>& indices) {
    for (const auto& line : roads) {
        if (line.size() < 2) continue;
        if (vertices.size() + 2 * line.size() > 65535) break;
        for (size_t i = 0; i < line.size(); ++i) {
            // Across the way from the point before to the one after.
            const auto &a = line[i ? i - 1 : 0], &b = line[std::min(i + 1, line.size() - 1)];
            const float x = b[0] - a[0], z = b[2] - a[2], length = std::max(std::sqrt(x * x + z * z), 1.0f);
            for (const float side : {-half, half})
                vertices.push_back(place(line[i][0] - z / length * side, line[i][2] + x / length * side));
            if (i == 0) continue;
            const size_t n = vertices.size() - 4;
            for (const size_t k : {0, 1, 2, 2, 1, 3}) indices.push_back(uint16_t(n + k));
        }
    }
}

DistrictMap::DistrictMap(gfx::Device& device, const RoadLines& roads) : device_(device) {
    core::Vec3 low{1e30f, 0, 1e30f}, high{-1e30f, 0, -1e30f};
    for (const auto& line : roads) {
        for (const auto& p : line) {
            low = {std::min(low.x, p[0]), 0, std::min(low.z, p[2])};
            high = {std::max(high.x, p[0]), 0, std::max(high.z, p[2])};
        }
    }
    if (low.x > high.x) throw std::runtime_error("no roads to map");
    middle_ = (low + high) * 0.5f;
    const float x = (high.x - low.x) * 0.5f, z = (high.z - low.z) * 0.5f;
    turned_ = z > x;
    across_ = std::max(x, z);
    down_ = std::min(x, z);
    const float half = std::max(kRoadHalf, across_ * 2.0f * kThinnest);
    roads_ = ribbons(roads, half);
    edges_ = ribbons(roads, half * kEdge);
    // An arrowhead pointing along z, and a square, both -1 to 1.
    arrow_ = {device.createMesh({place(0, 1.2f), place(0.8f, -0.9f), place(0, -0.45f), place(-0.8f, -0.9f)},
                                {0, 1, 2, 0, 2, 3}),
              6};
    square_ = {device.createMesh({place(-1, -1), place(1, -1), place(-1, 1), place(1, 1)}, {0, 1, 2, 2, 1, 3}), 6};
}

DistrictMap::~DistrictMap() {
    for (const Mesh& m : {roads_, edges_, arrow_, square_}) {
        if (m.id) device_.destroyMesh(m.id);
    }
}

DistrictMap::Mesh DistrictMap::ribbons(const RoadLines& roads, float half) {
    std::vector<gfx::Vertex> vertices;
    std::vector<uint16_t> indices;
    roadRibbons(roads, half, vertices, indices);
    return {device_.createMesh(vertices, indices), uint32_t(indices.size())};
}

void DistrictMap::draw(gfx::Device& device, float width, float height, const float room[4], core::Vec3 position,
                       core::Vec3 forward, const float colour[3]) const {
    const auto shape = [&](const Mesh& mesh, const core::Mat4& model, const float tint[4], bool wholeFrame = false) {
        gfx::DrawCall call;
        call.wholeFrame = wholeFrame;
        call.mesh = mesh.id;
        call.indexCount = mesh.indexCount;
        call.shading = gfx::Shading::Unlit;
        call.blend = gfx::BlendMode::AlphaBlend;
        call.overlay = true;
        call.fog = false;
        call.doubleSided = true;
        call.model = model;
        std::copy(tint, tint + 4, call.tint);
        device.draw(call);
    };
    // The square's x and z over the whole screen, the strips beside the
    // layout of a wider one too.
    const core::Mat4 cover{{1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 1}};
    shape(square_, cover, kShade, true);

    // From straight above, fitted to the room by the tighter side.
    const float aspect = width / height;
    const float halfHeight = std::max(down_ / (room[3] - room[1]), across_ / aspect / (room[2] - room[0]));
    const float up = 1.0e5f;
    const core::Mat4 view = core::Mat4::lookAt(middle_ + core::Vec3{0, up, 0}, middle_,
                                               turned_ ? core::Vec3{1, 0, 0} : core::Vec3{0, 0, 1});
    const core::Mat4 aside = core::Mat4::translation({room[0] + room[2] - 1, 1 - room[1] - room[3], 0});
    const core::Mat4 map = aside * core::Mat4::orthographic(halfHeight * aspect, halfHeight, 1.0f, 2 * up) * view;
    const float dark[4] = {0, 0, 0, 1}, white[4] = {1, 1, 1, 1}, paint[4] = {colour[0], colour[1], colour[2], 1};
    shape(edges_, map, dark);
    shape(roads_, map, white);

    const float length = std::max(std::sqrt(forward.x * forward.x + forward.z * forward.z), 1e-4f);
    const float fx = forward.x / length, fz = forward.z / length;
    for (const bool edge : {true, false}) {
        const float size = halfHeight * 2.0f * kArrow * (edge ? 1.45f : 1.0f);
        const core::Mat4 car{
            {fz * size, 0, fx * size, position.x, 0, 1, 0, 0, -fx * size, 0, fz * size, position.z, 0, 0, 0, 1}};
        shape(arrow_, map * car, edge ? dark : paint);
    }
}

} // namespace scene
