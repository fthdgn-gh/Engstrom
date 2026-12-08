#pragma once

// What the viewer draws on a track besides its models: the particle effects
// (the weather's camera effects, the track's placed ones, leaves and
// litter), the sun's and the lamps' flares, and the cars' own effects
// (car_visuals.h).

#include "game/race/weather.h"
#include "physics/collision_mesh.h"
#include "play/car_visuals.h"
#include "play/race_driver.h"
#include "scene/effects/effect_material.h"
#include "scene/effects/light_flares.h"
#include "scene/effects/particle_effect.h"
#include "scene/effects/screen_drops.h"
#include "scene/track/track_model.h"

#include <memory>
#include <string>
#include <vector>

namespace play {

class TrackEffects {
public:
    // `ground` and `driver` may be null (a track without a race). `cars` are
    // the car models whose lights flare (a race's, or the one on a track).
    // `seed` is the arcade race number (1 without one): it picks the leaves'
    // patches and the neon colours. `xboxEffects` adds what only the Xbox
    // game draws (the camera's ground rush). `split`: split screen's
    // (docs/formats/split-screen.md): no wheel smoke, sand or spray, the
    // flares' distances halved.
    TrackEffects(gfx::Device& device, const std::string& installDir, const std::string& track,
                 const scene::TrackModel& trackModel, const game::WeatherPreset& weather,
                 const physics::CollisionMesh* ground, const RaceDriver* driver,
                 std::vector<const scene::CarModel*> cars, int seed, bool xboxEffects = false, bool split = false);

    // The camera this frame: where it is, its view matrix and horizontal
    // field of view.
    struct View {
        core::Vec3 eye;
        core::Mat4 matrix;
        float fovX = 1.0f;
        float width = 0, height = 0;  // the frame in pixels
        bool sheltered = false;       // the camera in a tunnel: no rain effects
    };
    // Moves the cars' effects on a frame, then draws, in the game's order:
    // skid marks, the cars' shadows, neon and beams, the particle effects,
    // the sun's flare, the lamps' and cars' flares, the drops on the screen.
    // `time` is the race clock (or the viewer's), `rain` the camera effects'
    // amount, `wetness` the road's (game::Weather).
    void draw(gfx::Device& device, const View& view, float seconds, float time, float rain, float wetness);
    // The lamps' and cars' flare reflections, into a face of the cars'
    // environment cube rendered at `centre`.
    void drawReflections(const core::Vec3& centre) { lightFlares_->drawReflections(centre); }
    // The lamps' and cars' wet-road streaks, into the puddles' mirror
    // (drawn with the main view's camera).
    void drawStreaks(const View& view);

    // Outside a frame, before it: the cars' projected shadows
    // (CarVisuals::renderShadows), and the SHADOWS option that turns them on.
    void renderShadows(const core::Vec3& eye, bool widescreen) { cars_->renderShadows(eye, widescreen); }
    void setShadows(bool on) { cars_->setShadows(on); }
    std::vector<bool> crashBursts() const { return cars_->crashBursts(); }
    // The in-car view's own car: none of its decals, shadows or flames (-1: none).
    void hideCar(int car) { cars_->setHidden(car); }
    float carLightLevel(int car) const { return cars_->lightLevel(car); }

    // The leaves or litter on or off: the game draws none with TRACK DETAIL
    // below 0.1 (docs/formats/effects.md, "Leaves and litter").
    void setLeaves(bool on) { leaves_ = on; }

    // The effect definitions (the track's sounds take their settings).
    const assets::EffectDefs& defs() const { return defs_; }

private:
    void createEffects(const std::string& track, const game::WeatherPreset& weather, int seed, bool xboxEffects);

    gfx::Device& device_;
    std::string installDir_;
    const scene::TrackModel& track_;
    const physics::CollisionMesh* ground_;
    const RaceDriver* driver_;
    // The particle effects: their definitions (effectsdefs_com.txt, the
    // weather preset's set, mods' effects/) and materials.
    std::unique_ptr<scene::EffectMaterials> materials_;
    assets::EffectDefs defs_;
    // Effects that follow the camera (the preset's camera-effects: in the
    // wet the rain, its splashes and the drops on the screen).
    std::vector<std::unique_ptr<scene::ParticleEffect>> cameraEffects_;
    // Among them the drops on the screen (SMEAR), drawn last.
    std::unique_ptr<scene::ScreenDrops> screenDrops_;
    float screenDropsIntensity(float rain, float wetness) const;
    // Effects the track places (.dlh effect_<name> nodes: drain steam...),
    // emitting where they stand at full amount, and leaves or litter.
    std::vector<std::unique_ptr<scene::ParticleEffect>> placedEffects_;
    size_t leavesFrom_ = 0;  // the leaves' patches are the placed effects from here
    bool leaves_ = true;
    struct Follow {  // ours (a flare's or placed effect's index) <- the track's (moving)
        size_t mine = 0, track = 0;
    };
    std::vector<Follow> movingFlares_, movingEffects_;
    // The flares: the lamps' (every .dlh node with a LIGHTFLARE key) and the
    // cars' lights (added by cars_).
    std::unique_ptr<scene::LightFlares> lightFlares_;
    std::unique_ptr<CarVisuals> cars_;
};

} // namespace play
