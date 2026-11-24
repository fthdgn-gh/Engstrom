#pragma once

// The sun: a light flare 200000 cm from the camera, made at race setup
// (docs/formats/effects.md, "The sun"). Its azimuth is LightDirection1's, its
// elevation SunAngle (the light's own when 0). It draws its
// flare (SunFlare, half-size 1000 x SunFlareSize) over the scene and its
// reflection (SunReflection, half-diagonal 4000 x SunReflectionSize) into
// the cars' environment map. SunShape and SunSize are read but never drawn.
// Docs: docs/formats/effects.md, "The sun".

#include "assets/track/atmosphere.h"
#include "core/game_files.h"
#include "core/math.h"
#include "gfx/device.h"

#include <array>

namespace scene {

class Sun {
public:
    // `light`: LightDirection1, the way the light travels.
    Sun(gfx::Device& device, core::GameFiles& files, const assets::AtmosphereFile& atm, const core::Vec3& light);
    ~Sun();
    Sun(const Sun&) = delete;
    Sun& operator=(const Sun&) = delete;

    // The flare over the scene:
    // camera-facing (the camera's right and up axes), additive, depth-tested
    // as the game draws flares without occlusion queries.
    void drawFlare(gfx::Device& device, const core::Vec3& eye, const core::Vec3& right, const core::Vec3& up);
    // The reflection, in a face of the environment cube rendered at
    // `centre`.
    void drawReflection(gfx::Device& device, const core::Vec3& centre);

private:
    gfx::TextureId load(core::GameFiles& files, const std::string& name, gfx::Sampler& sampler);
    void drawQuad(gfx::Device& device, gfx::MeshId& mesh, const std::array<core::Vec3, 4>& corners,
                  gfx::TextureId texture, const gfx::Sampler& sampler, const core::Vec3* test = nullptr);

    gfx::Device& device_;
    core::Vec3 direction_;  // the way the light travels (D)
    gfx::TextureId flare_ = 0, reflection_ = 0;
    gfx::Sampler flareSampler_, reflectionSampler_;
    float flareHalfSize_ = 0;                         // 1000 x SunFlareSize
    float reflectionHalfSize_ = 0;                    // 4000 x SunReflectionSize
    gfx::MeshId flareMesh_ = 0, reflectionMesh_ = 0;  // rebuilt round the camera
};

} // namespace scene
