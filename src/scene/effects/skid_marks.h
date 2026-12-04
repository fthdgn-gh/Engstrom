#pragma once

// Skid marks (the TRACKS effects): each wheel of a car lays flat ribbons
// 10 cm above its tyre's contact point while it slides or spins enough
// (on sand: always), a point every 70.7 cm of travel. A car keeps a fixed
// number of the latest points for all four wheels together; older ones go,
// with no fading by age. Dry races only (the caller's choice).
// Docs: docs/formats/effects.md, "Skid marks".
//
// SkidMarks lays one car's marks (no graphics); SkidMarkRenderer draws the
// ribbons of every car.

#include "assets/effects/effect_defs.h"
#include "core/math.h"
#include "gfx/device.h"
#include "scene/effects/effect_material.h"

#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <random>
#include <vector>

namespace scene {

// A mark ready to draw: two edges a point.
struct SkidRibbon {
    struct Point {
        core::Vec3 plus, minus;  // the two edges, world, cm
        uint8_t alphaPlus = 0, alphaMinus = 0;
        float u = 0;  // along the mark: 0, 1, 0, 1...
    };
    const assets::EffectDef* def = nullptr;  // its material and colour
    std::vector<Point> points;
};

class SkidMarks {
public:
    // The definition for a surface id (surfaceeffects.txt's TRACKS), or
    // nullptr; `tarmac` (tracks_tarmac) is where every wheel starts.
    using DefinitionFor = std::function<const assets::EffectDef*(int surface)>;

    // `cars`: the cars in the race, which share NUM_POINTS and the 240
    // ribbons a wheel may keep.
    SkidMarks(const assets::EffectDef& tarmac, DefinitionFor definitionFor, int cars, uint32_t seed);

    // A wheel as the car's effects read it (game::CarEffects::Wheel).
    struct Wheel {
        bool contact = false;
        int surface = 0;   // 0 tarmac, 1 sand, 2 grass
        core::Vec3 point;  // the contact point, world, cm
        float spin = 0, slide = 0;
    };
    // One frame. `laying` false ends every mark (a muted or paused car).
    void update(const std::array<Wheel, 4>& wheels, bool laying = true);

    // The ribbons within LOD_OFF_MUL (60 m for tracks) of `eye`, appended.
    void ribbons(const core::Vec3& eye, std::vector<SkidRibbon>& out) const;

    // For tests: the ribbons wheel `w` keeps, and the points of all of them.
    size_t strips(int w) const { return wheels_[size_t(w)].ribbons.size(); }
    size_t points() const;

private:
    // A point of a mark: where it is and how dark each edge is.
    struct Mark {
        core::Vec3 at;                // the contact point, world, cm
        uint8_t left = 0, right = 0;  // edge strengths, 0..255
        float halfWidth = 0;          // 117..127, times START_SIZE
        uint32_t laid = 0;            // the car's point count when it was laid
    };
    struct Ribbon {
        const assets::EffectDef* def = nullptr;
        std::deque<Mark> marks;  // the last one follows the wheel while the mark is open
    };
    // What one wheel is laying.
    struct Laying {
        const assets::EffectDef* look = nullptr;    // the definition its marks use
        const assets::EffectDef* ground = nullptr;  // the ground's, under the wheel now
        bool switching = false;                     // the ground's takes over next frame
        int surface = 0;
        bool open = false;             // the newest ribbon is still being laid
        core::Vec3 lastPoint;          // where it last added a point
        float brightness[2] = {1, 1};  // the open point's random shading, per edge
        std::deque<Ribbon> ribbons;    // oldest first
    };

    float random01();
    Mark freshMark(const core::Vec3& at);
    void openRibbon(Laying& wheel, const Mark& first);
    void forgetOld();

    DefinitionFor definitionFor_;
    size_t keep_ = 0;        // points a car keeps (NUM_POINTS over the cars)
    size_t maxRibbons_ = 0;  // ribbons a wheel keeps
    uint32_t laid_ = 0;      // points laid so far, all wheels together
    std::array<Laying, 4> wheels_;
    std::minstd_rand random_;
};

// Draws ribbons, one draw call per material (the definition's
// MATERIAL_NAME: Vert-Col Alpha Blend, the texture giving the alpha).
class SkidMarkRenderer {
public:
    SkidMarkRenderer(gfx::Device& device, EffectMaterials& materials) : device_(device), materials_(materials) {}
    ~SkidMarkRenderer();
    SkidMarkRenderer(const SkidMarkRenderer&) = delete;
    SkidMarkRenderer& operator=(const SkidMarkRenderer&) = delete;

    void draw(const std::vector<SkidRibbon>& ribbons);

private:
    gfx::Device& device_;
    EffectMaterials& materials_;
    std::vector<gfx::MeshId> meshes_;  // stream meshes, one a batch (reused frame to frame)
};

} // namespace scene
