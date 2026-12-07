#pragma once

// Light flares: the glow of the
// track's lamps, a camera-facing additive quad per light. The game draws
// them after the scene, over it: the
// share of a 32x32-pixel point in front of the scene's depth (an occlusion
// query in the game, gfx::DrawCall::occlusion here) fades each.
// Flares with a reflection texture also show in the cars' environment map,
// those with a Y reflection as a streak in the wet road's puddles. Docs:
// docs/formats/effects.md "Light flares".

#include "assets/effects/light_flare.h"
#include "core/math.h"
#include "gfx/device.h"
#include "scene/effects/effect_material.h"

#include <array>
#include <functional>
#include <string>
#include <vector>

namespace scene {

// The corners of a flare's reflection at `p` as seen from `eye` (a
// billboard facing it, turned 45 degrees, `half` its half-diagonal), in the
// order of uv (0,0), (1,0), (0,1), (1,1).
std::array<core::Vec3, 4> flareReflectionCorners(const core::Vec3& p, const core::Vec3& eye, float half);

class LightFlares {
public:
    LightFlares(gfx::Device& device, EffectMaterials& materials) : device_(device), materials_(materials) {}
    ~LightFlares();
    LightFlares(const LightFlares&) = delete;
    LightFlares& operator=(const LightFlares&) = delete;

    // A flare at a node: the light at its origin, the beam along its -Y.
    // Returns its index for place() and enable().
    size_t add(const assets::LightFlareDesc& desc, const core::Mat4& world);
    size_t size() const { return flares_.size(); }

    // Moves flare `index` with its node (a car's lights).
    void place(size_t index, const core::Mat4& world);
    // Switches it on or off (the flare's enabled flag, on at first).
    void enable(size_t index, bool on) { flares_[index].enabled = on; }
    // The renderer's detail (1; split screen 0.5): the fade distances' scale.
    void setDetail(float detail) { detail_ = detail; }

    // A quad for every flare, then one draw per texture.
    // `right` and `up` are the camera's axes; `sinFov` the sine of its
    // horizontal field of view.
    void draw(const core::Vec3& eye, const core::Vec3& right, const core::Vec3& up, float sinFov);
    // The reflections, into a face of the environment cube rendered at
    // `centre` (flareReflectionCorners).
    void drawReflections(const core::Vec3& centre);

    // The ground under (x, z) searched down from `fromY`, false if none.
    using GroundQuery = std::function<bool(float x, float z, float fromY, float& y)>;
    // The wet-road streaks, into the puddles' mirror: at
    // each light mirrored below the ground under it, within 200 m, a
    // camera-facing rectangle YREFLECT_SIZE_X x _Y, alpha from
    // ALPHA_BOTTOM to ALPHA_TOP, faded by the angle off the mirrored beam.
    void drawStreaks(const core::Vec3& eye, const core::Vec3& right, const core::Vec3& up, const GroundQuery& ground);

private:
    struct Flare {
        core::Vec3 position;
        core::Vec3 beam;  // unit, the way the light shines
        float cosMin = 0, cosMax = 0;
        float size = 0;
        float offset = 0;  // LIGHTFLARE_OFFSET: the occlusion test's point along the beam
        size_t batch = 0;
        long reflectionBatch = -1;  // LIGHTFLARE_REFLECTION's, or none
        float reflectionHalf = 0;   // LIGHTFLARE_REFLECTION_SIZE / 2
        long streakBatch = -1;      // LIGHTFLARE_YREFLECTION's, or none
        float streakSize[2] = {0, 0};
        float streakAlpha[2] = {0, 0};  // bottom, top (0-255)
        // The ground under the light, found again when it moves across
        //.
        float groundAt[2] = {0, 0};
        float ground = 0;
        bool groundKnown = false;
        bool enabled = true;
    };
    struct Batch {
        gfx::TextureId texture = 0;
        gfx::Sampler sampler;
        gfx::MeshId meshes[3] = {0, 0, 0};  // this frame's quads, by Pass
    };
    enum class Pass { Flares, Reflections, Streaks };
    size_t batchFor(const std::string& texture);
    void drawBatches(const std::vector<std::vector<gfx::Vertex>>& vertices, Pass pass);

    gfx::Device& device_;
    EffectMaterials& materials_;
    std::vector<Flare> flares_;
    std::vector<Batch> batches_;
    std::vector<std::string> batchTextures_;
    float detail_ = 1.0f;
};

} // namespace scene
