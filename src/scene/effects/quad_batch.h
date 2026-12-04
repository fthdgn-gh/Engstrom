#pragma once

// Quads collected over a frame and drawn as one mesh: the game's particle
// effects (rain, splashes, smoke, leaves...) each fill a dynamic vertex
// buffer with four vertices a particle (D3D's 0x18-byte position, colour, uv)
// and draw it with their material. One QuadBatch per effect: begin(), add
// quads, draw(). Its one stream mesh is refilled at the first draw after a
// begin() (gfx::Device::updateStreamMesh); drawing again reuses it.

#include "core/math.h"
#include "gfx/device.h"

#include <cstdint>
#include <vector>

namespace scene {

class QuadBatch {
public:
    explicit QuadBatch(gfx::Device& device) : device_(device) {}
    ~QuadBatch();
    QuadBatch(const QuadBatch&) = delete;
    QuadBatch& operator=(const QuadBatch&) = delete;

    void begin();

    // Corners in the order the game writes them: bottom-left, top-left,
    // bottom-right, top-right, with their UVs (u0, v0) top-left to (u1, v1)
    // bottom-right. Colour RGBA 0..255.
    void add(const core::Vec3& bottomLeft, const core::Vec3& topLeft, const core::Vec3& bottomRight,
             const core::Vec3& topRight, const uint8_t colour[4], float u0 = 0, float v0 = 0, float u1 = 1,
             float v1 = 1);
    // A square facing the camera: centre, half size along the camera's right
    // and up axes, turned by `angle` (radians) in the view plane.
    void addFacing(const core::Vec3& centre, float halfSize, float angle, const core::Vec3& right, const core::Vec3& up,
                   const uint8_t colour[4], float u0 = 0, float v0 = 0, float u1 = 1, float v1 = 1);

    // Replaces the UVs of the quad added last, corner by corner in add()'s
    // order (for textures turned by 90-degree steps).
    void setLastUvs(float u0, float v0, float u1, float v1, float u2, float v2, float u3, float v3);

    size_t size() const { return vertices_.size() / 4; }

    // Draws what was added with `call`'s material settings (texture,
    // sampler, blend, shading, tint...); its mesh and index count are set here.
    void draw(gfx::Device& device, gfx::DrawCall call);

private:
    gfx::Device& device_;
    gfx::MeshId mesh_ = 0;
    bool filled_ = false;  // the mesh holds what was added since begin()
    std::vector<gfx::Vertex> vertices_;
    std::vector<uint16_t> indices_;
};

} // namespace scene
