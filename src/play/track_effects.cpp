#include "play/track_effects.h"

#include "assets/track/intro_camera.h"
#include "assets/track/route_spline.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/sections.h"
#include "core/text.h"
#include "play/target_limits.h"
#include "scene/effects/ground_rush_effect.h"
#include "scene/effects/leaves_effect.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <random>

namespace play {

namespace {
constexpr float kSplitDetail = 0.5f;  // split screen's renderer detail (docs/formats/split-screen.md)
} // namespace

TrackEffects::TrackEffects(gfx::Device& device, const std::string& installDir, const std::string& track,
                           const scene::TrackModel& trackModel, const game::WeatherPreset& weather,
                           const physics::CollisionMesh* ground, const RaceDriver* driver,
                           std::vector<const scene::CarModel*> cars, int seed, bool xboxEffects, bool split)
    : device_(device), installDir_(installDir), track_(trackModel), ground_(ground), driver_(driver) {
    materials_ = std::make_unique<scene::EffectMaterials>(device, installDir);
    lightFlares_ = std::make_unique<scene::LightFlares>(device, *materials_);
    if (split) lightFlares_->setDetail(kSplitDetail);
    for (size_t i = 0; i < trackModel.lightFlares().size(); ++i) {
        const scene::TrackModel::PlacedFlare& flare = trackModel.lightFlares()[i];
        const size_t index = lightFlares_->add(flare.desc, flare.transform);
        if (flare.moving) movingFlares_.push_back({index, i});
    }
    createEffects(track, weather, seed, xboxEffects);
    CarVisuals::Shared shared{device, installDir, trackModel, *materials_, defs_, *lightFlares_, ground};
    shared.wheelEffects = !split;
    cars_ = std::make_unique<CarVisuals>(shared, driver, std::move(cars), weather, seed);
}

void TrackEffects::createEffects(const std::string& track, const game::WeatherPreset& weather, int seed,
                                 bool xboxEffects) {
    const float detail = targetLimits().effectDetail;
    defs_ = scene::loadEffectDefs(installDir_, weather.effects, detail);
    const physics::CollisionMesh* ground = ground_;
    // Down as far as the game's ground query reaches (2e6 cm).
    scene::EffectContext context{device_, *materials_, [ground](float x, float z, float fromY, float& y) {
                                     return ground && ground->groundHeight(x, z, fromY, y, 2e6f);
                                 }};
    context.detail = detail;
    context.groundSurface = [ground](float x, float z, float fromY, float& y, int& surface) {
        if (!ground) return false;
        const float origin[3] = {x, fromY, z}, down[3] = {0, -1, 0};
        physics::RayHit hit;
        if (!ground->raycast(origin, down, 2.0f * std::fabs(fromY) + 1.0f, hit)) return false;
        y = hit.point[1];
        surface = int(ground->surface(hit.surface).type);
        return true;
    };
    context.wall = [ground](const core::Vec3& from, const core::Vec3& to, core::Vec3& at) {
        const float a[3] = {from.x, from.y, from.z}, b[3] = {to.x, to.y, to.z};
        physics::RayHit hit;
        if (!ground || !ground->raycastWalls(a, b, hit)) return false;
        at = {hit.point[0], hit.point[1], hit.point[2]};
        return true;
    };
    context.lightMap = track_.lightMap();
    context.xboxEffects = xboxEffects;
    context.night = track_.night();
    int groundRushSlot = 0;  // the camera's slots, in the order it makes them
    for (const std::string& name : driver_ ? weather.cameraEffects : std::vector<std::string>{}) {
        if (const assets::EffectDef* def = defs_.find(name)) {
            if (def->baseType == "SMEAR") {
                screenDrops_ = std::make_unique<scene::ScreenDrops>(*def, context);
            } else if (auto effect = scene::createEffect(*def, context)) {
                if (auto* rush = dynamic_cast<scene::GroundRushEffect*>(effect.get())) rush->setSlot(groundRushSlot++);
                cameraEffects_.push_back(std::move(effect));
            }
        } else {
            core::logWarning("weather " + weather.name + ": no effect " + name);
        }
    }
    // Sound-only placed effects (no points: the aircraft) are left to the audio.
    for (size_t i = 0; i < track_.placedEffects().size(); ++i) {
        const scene::TrackModel::PlacedEffect& placed = track_.placedEffects()[i];
        const assets::EffectDef* def = defs_.find(placed.effect);
        if (!def || def->points <= 0) continue;
        if (auto effect = scene::createEffect(*def, context)) {
            effect->setEmitter(placed.transform.transformPoint({0, 0, 0}));
            effect->setAmount(1.0f);
            if (placed.moving) movingEffects_.push_back({placedEffects_.size(), i});
            placedEffects_.push_back(std::move(effect));
        }
    }
    leavesFrom_ = placedEffects_.size();
    // Leaves or litter along the racing line (effects.md, "Leaves and litter"): a patch at about
    // 30% of the FAST line's points, the effect by track
    // (config/scattered-effects.toml).
    if (const auto byTrack = assets::readByTrack("scattered-effects.toml"); !byTrack.empty()) {
        const auto it = byTrack.find(core::toLower(track));
        const assets::EffectDef* def = it == byTrack.end() ? nullptr : defs_.find(it->second);
        const auto fast = track_.route().splines.find("FAST");
        if (def && def->baseType == "LEAVES" && fast != track_.route().splines.end()) {
            std::minstd_rand chance(uint32_t(std::max(1, seed)) * 104729u);
            for (const assets::SplinePoint& point : fast->second) {
                if (float(chance() % 32768) / 32767.0f >= 0.3f) continue;
                auto patch = std::make_unique<scene::LeavesEffect>(*def, context);
                patch->setEmitter({point.position[0], point.position[1], point.position[2]});
                patch->placeAll();
                placedEffects_.push_back(std::move(patch));
            }
        }
    }
}

void TrackEffects::draw(gfx::Device& device, const View& view, float seconds, float time, float rain, float wetness) {
    // Lights and effects on moving objects (the aircraft) follow them.
    for (const Follow& f : movingFlares_) lightFlares_->place(f.mine, track_.lightFlares()[f.track].transform);
    for (const Follow& f : movingEffects_) {
        placedEffects_[f.mine]->setEmitter(track_.placedEffects()[f.track].transform.transformPoint({0, 0, 0}));
    }
    // (Timed in stages: how much is simulation, which a job could take.)
    static core::Section& carsUpdate = core::section("effects: cars' update");
    static core::Section& onGround = core::section("effects: on the ground (draws)");
    static core::Section& particles = core::section("effects: particles (update + draws)");
    static core::Section& carParticles = core::section("effects: cars' particles (update + draws)");
    static core::Section& flares = core::section("effects: sun and flares");
    {
        const core::SectionTimer timer(carsUpdate);
        cars_->update(seconds, wetness);
    }
    {
        const core::SectionTimer timer(onGround);
        cars_->drawOnGround(device, view.eye);
    }
    const core::Mat4& m = view.matrix;
    const core::Vec3 right = {m.m[0], m.m[1], m.m[2]}, up = {m.m[4], m.m[5], m.m[6]};
    // The particle effects: the weather's, the track's, the cars' smoke.
    scene::EffectFrame frame;
    frame.seconds = seconds;
    frame.eye = view.eye;
    frame.right = right;
    frame.up = up;
    frame.forward = {m.m[8], m.m[9], m.m[10]};
    frame.time = time;
    std::memcpy(frame.colour, track_.effectLit(), sizeof frame.colour);
    std::memcpy(frame.shade, track_.effectShade(), sizeof frame.shade);
    for (int i = 0; driver_ && i < driver_->session().carCount(); ++i) {
        const physics::Vehicle& v = *driver_->session().car(i).vehicle;
        const core::Mat4 p = v.placement();
        frame.movers.push_back({{p.m[3], p.m[7], p.m[11]}, v.velocity() * 100.0f});
    }
    // The camera sets its effects' amount to the rain's intensity, 0 under
    // cover (docs/formats/effects.md, "Rain (wet races)").
    {
        const core::SectionTimer timer(particles);
        for (auto& effect : cameraEffects_) {
            effect->setEmitter(view.eye);
            effect->setAmount(view.sheltered ? 0.0f : rain);
            effect->draw(device, frame);
        }
        const size_t placed = leaves_ ? placedEffects_.size() : leavesFrom_;
        for (size_t i = 0; i < placed; ++i) placedEffects_[i]->draw(device, frame);
    }
    {
        const core::SectionTimer timer(carParticles);
        cars_->drawParticles(device, frame);
    }
    // The sun's flare, the lamps' and the cars', over the scene
    // (docs/formats/effects.md, "Light flares").
    {
        const core::SectionTimer timer(flares);
        track_.drawSun(device);
        lightFlares_->draw(view.eye, right, up, std::sin(view.fovX));
    }
    // The drops on the screen, after the scene, as the game ends a view.
    if (screenDrops_) {
        frame.width = view.width;
        frame.height = view.height;
        screenDrops_->setIntensity(view.sheltered ? 0.0f : screenDropsIntensity(rain, wetness));
        screenDrops_->draw(device, frame);
    }
}

float TrackEffects::screenDropsIntensity(float rain, float wetness) const {
    // The camera's intensity: 0.2 x the rain, plus, in the slipstream
    // of a car throwing spray, 0.8 x its spray x the road's wetness x how
    // close to the slipstream point. (Under cover: 0, see draw.)
    float intensity = 0.2f * rain;
    if (!driver_) return intensity;
    const int me = driver_->session().playerIndex();
    if (me < 0) return intensity;
    const game::RaceSession::Car& car = driver_->session().car(me);
    if (car.slipstreamOf >= 0) {
        intensity += (1.0f - car.slipstreamDistance) * cars_->spray(car.slipstreamOf) * wetness * 0.8f;
    }
    return intensity;
}

void TrackEffects::drawStreaks(const View& view) {
    const core::Mat4& m = view.matrix;
    const physics::CollisionMesh* ground = ground_;
    lightFlares_->drawStreaks(
        view.eye, {m.m[0], m.m[1], m.m[2]}, {m.m[4], m.m[5], m.m[6]},
        [ground](float x, float z, float fromY, float& y) { return ground && ground->groundHeight(x, z, fromY, y); });
}

} // namespace play
