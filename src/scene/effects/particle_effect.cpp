#include "scene/effects/particle_effect.h"

#include "core/game_files.h"
#include "core/log.h"
#include "scene/effects/ground_rush_effect.h"
#include "scene/effects/leaves_effect.h"
#include "scene/effects/rain_effect.h"
#include "scene/effects/screen_drops.h"
#include "scene/effects/smoke_effect.h"
#include "scene/effects/sparks_effect.h"

#include <algorithm>
#include <cmath>

namespace scene {

assets::EffectDefs loadEffectDefs(const std::string& installDir, const std::string& set, float detail) {
    assets::EffectDefs defs(detail);
    core::GameFiles files(installDir);
    files.mount("scripts.dat");
    for (const std::string& name : {std::string("effectsdefs_com.txt"), "effectsdefs_" + set + ".txt"}) {
        if (auto text = files.read(name)) {
            defs.add(std::string(text->begin(), text->end()), name);
        } else {
            core::logWarning("no effect definitions " + name);
        }
    }
    for (const core::GameFiles::ModFile& f : core::GameFiles::modFiles("effects")) {
        if (auto text = core::GameFiles::readFile(f.path)) defs.add(std::string(text->begin(), text->end()), f.path);
    }
    return defs;
}

core::Vec3 windAt(const core::Vec3& p, const core::Vec3& emitterVelocity, const EffectFrame& frame) {
    constexpr float kNear = 200.0f;        // cm
    constexpr float kRange = 100.0f;
    constexpr float kPushGain = 50.0f;
    constexpr float kPushCap = 15.0f;
    constexpr float kMaxSpeed = 10000.0f;  // cm/s
    constexpr float kGust = 50.0f;         // cm/s
    core::Vec3 w{};
    for (const Mover& m : frame.movers) {
        const core::Vec3 d = p - m.position;
        float q = 3.0f * core::dot(d, d);
        if (q >= kRange * kNear * kNear) continue;
        q = std::max(q - kNear * kNear, 1.0f);
        const float speed = std::sqrt(core::dot(m.velocity, m.velocity));
        const core::Vec3 relative = (speed > kMaxSpeed ? core::Vec3{} : m.velocity) - emitterVelocity;
        const float k = std::min(std::sqrt(core::dot(relative, relative)) / q * kPushGain, kPushCap);
        w = w + d * k;
    }
    w.x += kGust * std::cos(p.x * 0.002f + frame.time * 1.0f);
    w.z += kGust * std::sin(p.z * 0.003f + frame.time * 1.5f);
    return w;
}

std::unique_ptr<ParticleEffect> createEffect(const assets::EffectDef& def, EffectContext& context) {
    // BASE_TYPE: SMOKE 0, FRAMEBUFFER 1, WHEELSPIN 2, LEAVES 3,
    // TRACKS 4, SPARKS 5, FLAKES 6, GROUNDRUSH 7, FLAT 8, RAIN 9, SPLASH 10,
    // SMEAR 11, GRASS 12.
    if (def.baseType == "SMOKE" || def.baseType == "WHEELSPIN") return std::make_unique<SmokeEffect>(def, context);
    if (def.baseType == "LEAVES") return std::make_unique<LeavesEffect>(def, context);
    if (def.baseType == "RAIN") return std::make_unique<RainEffect>(def, context);
    if (def.baseType == "SPLASH") return std::make_unique<RainSplashes>(def, context);
    if (def.baseType == "SPARKS") return std::make_unique<SparksEffect>(def, context);
    // GROUNDRUSH (ground_rush_street, ground_rush_scrub, made by the camera
    // in dry races): the PC game builds it, but its per-frame step is a stub
    // (returns 1), so it never draws; the Xbox game draws it.
    if (def.baseType == "GROUNDRUSH") {
        return context.xboxEffects ? std::make_unique<GroundRushEffect>(def, context) : nullptr;
    }
    if (def.baseType == "SMEAR") return std::make_unique<ScreenDrops>(def, context);
    core::logInfo("effect " + def.name + ": class " + def.baseType + " not ported yet");
    return nullptr;
}

} // namespace scene
