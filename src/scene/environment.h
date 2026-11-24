#pragma once

// Environment maps: the cube maps car paint and glass reflect. The game
// renders one live on tracks; its menu scenes use fixed ones in textures.dat
// (garage_env, dealer_env, show1_env, arcade_env, scrapyard_env).

#include "core/math.h"
#include "gfx/device.h"

#include <functional>
#include <string>

namespace scene {

// Loads textures\<name>.dds (e.g. "garage_env") from the install's
// textures.dat as a cube map. Returns 0 if it is missing or not a cube map.
gfx::TextureId loadEnvironmentMap(gfx::Device& device, const std::string& installDir, const std::string& name);

// A face of a cube map: where it looks (90 degrees across, square).
struct CubeFace {
    core::Vec3 forward, up;
    // Whether a sphere (centre and radius, relative to the cube's centre)
    // may show in it: outside its four side planes it cannot.
    bool mayShow(const core::Vec3& offset, float radius) const;
};

// Renders faces of `cube` (from Device::createRenderCube) as seen from
// `centre`, the way the game renders a car's environment map on a track:
// those in the mask `faces` (bit i: face i in Direct3D's order, +X -X +Y
// -Y +Z -Z). `frame` supplies the frame-wide settings (atmosphere, clear
// colour); `draw` issues the draw calls for each face (it may leave out
// what the face cannot show).
constexpr unsigned kAllFaces = 0x3f;
void renderEnvironment(gfx::Device& device, gfx::TextureId cube, const core::Vec3& centre, gfx::FrameParams frame,
                       const std::function<void(gfx::Device&, const CubeFace&)>& draw, unsigned faces = kAllFaces);

} // namespace scene
