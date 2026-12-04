#pragma once

// The game's particle effects (effectsdefs_*.txt), one class per BASE_TYPE,
// made from their definitions by name, as the game makes them. Each draws itself every frame from what the frame
// gives it: where the camera is, the effect's amount (set by whatever owns
// it: the camera sets the rain's to the rain's intensity) and the scene
// colour. Docs: docs/formats/effects.md; status: docs/port/rendering-audit.md.

#include "assets/effects/effect_defs.h"
#include "assets/track/byte_map.h"
#include "core/math.h"
#include "gfx/device.h"
#include "scene/effects/effect_material.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace scene {

// Something that stirs the air: the cars, for the wind field (windAt below).
struct Mover {
    core::Vec3 position;  // cm
    core::Vec3 velocity;  // cm/s
};

struct EffectFrame {
    float seconds = 0;  // since the last frame
    float time = 0;     // the race clock (s): the sprites' roll, the gusts
    // The camera and its axes in the world (forward: into the screen).
    core::Vec3 eye, right, up, forward;
    // The effects' colours, set from the atmosphere when a race loads, RGB
    // 0..255: `colour` = 0.6 x (ambient + sun x its height)
    // (0.9 x ambient at night), `shade` = 0.6 x ambient (0.3 x at night).
    float colour[3] = {128, 128, 128};
    float shade[3] = {128, 128, 128};
    std::vector<Mover> movers;    // the cars
    float width = 0, height = 0;  // the frame in pixels (the screen drops)
};

// What effects may need from the world.
struct EffectContext {
    gfx::Device& device;
    EffectMaterials& materials;
    // The ground under (x, z), found by a ray down from `fromY`.
    std::function<bool(float x, float z, float fromY, float& y)> ground;
    // ... and its collision surface type (0 tarmac, 1 sand, 2 grass).
    using GroundSurface = std::function<bool(float x, float z, float fromY, float& y, int& surface)>;
    GroundSurface groundSurface{};
    // The nearest wall the segment `from`..`to` crosses from the road side,
    // and where (the camera's wall test).
    using WallBetween = std::function<bool(const core::Vec3& from, const core::Vec3& to, core::Vec3& hit)>;
    WallBetween wall{};
    // The track's light map (<track>_<n>.sqh; null: none, the light is 1).
    const assets::ByteMap* lightMap = nullptr;
    // The race is at night.
    bool night = false;
    // The Xbox game's effects the PC game has but never draws (GROUNDRUSH).
    bool xboxEffects = false;
    // The detail factor the definitions were loaded with (kEffectDetail).
    float detail = 8.0f;
};

// An effect instance: its definition,
// the amount its owner sets and where it is emitted from.
class ParticleEffect {
public:
    explicit ParticleEffect(const assets::EffectDef& def) : def_(def) {}
    virtual ~ParticleEffect() = default;

    // An amount between TRIGGER_LEVEL and
    // MIN_AMOUNT is raised to MIN_AMOUNT. Classes may add to it (SPARKS).
    virtual void setAmount(float amount) {
        amount_ = amount;
        if (def_.triggerLevel < amount && amount < def_.minAmount) amount_ = def_.minAmount;
    }
    float amount() const { return amount_; }
    // Where it is (world, cm) and how fast it moves (cm/s; the game zeroes
    // the velocity of effects not attached to anything).
    void setEmitter(const core::Vec3& position, const core::Vec3& velocity = {}) {
        position_ = position;
        velocity_ = velocity;
    }
    const assets::EffectDef& definition() const { return def_; }

    virtual void draw(gfx::Device& device, const EffectFrame& frame) = 0;

protected:
    assets::EffectDef def_;
    float amount_ = 0;
    core::Vec3 position_, velocity_;
};

// The game's detail factor (g_cmdLineNumericOption): set from
// the device's capabilities, 8 on capable hardware, 0.5 on weak, or from
// its command line. The definitions are scaled by it as they load
// (assets::EffectDefs); it also sizes the LEAVES patches. A small target
// takes a lower one (play::TargetLimits).
constexpr float kEffectDetail = 8.0f;

// The air at `p` (cm/s; the effects' wind): gusts of
// 50 cm/s that vary with place and time, plus a push away from each car
// within about 11.5 m by its speed relative to `emitterVelocity` (cars
// faster than 100 m/s count as still). The base wind is 0 (nothing sets it).
core::Vec3 windAt(const core::Vec3& p, const core::Vec3& emitterVelocity, const EffectFrame& frame);

// The same for many points of one emitter: each car's push worked out once a
// frame (set), not once a point. Keeps its storage from frame to frame.
class Wind {
public:
    void set(const core::Vec3& emitterVelocity, const EffectFrame& frame);
    core::Vec3 at(const core::Vec3& p) const;

private:
    struct Push {
        core::Vec3 position;
        float strength;  // |v_car - v_emitter| x the gain
    };
    std::vector<Push> pushes_;
    float time_ = 0;
};

// The effect definitions of a race: scripts.dat's effectsdefs_com.txt, then
// effectsdefs_<set>.txt (the weather preset's: dry or wet in the game), then
// every mod's effects/*.txt in load order, each replacing definitions of the
// same name (docs/port/modding.md).
// `detail`: the detail factor they are scaled by (kEffectDetail).
assets::EffectDefs loadEffectDefs(const std::string& installDir, const std::string& set, float detail);

// The effect for `def` by its BASE_TYPE; nullptr (and a log line) for
// classes not ported yet.
std::unique_ptr<ParticleEffect> createEffect(const assets::EffectDef& def, EffectContext& context);

} // namespace scene
