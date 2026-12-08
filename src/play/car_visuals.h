#pragma once

// What the cars add to the scene besides their models: their shadows and
// neon, the headlights' beam on the road at night, their skid marks, the
// tyre smoke and spray, the sparks, smoke and flakes of scrapes and crashes,
// the sand and spray thrown up by the wheels, the nitro flames, and their
// light flares (head- and brake lights).
// Docs: docs/formats/effects.md ("Car shadow and neon", "Skid marks", "Tyre smoke
// and spray", "Sparks", "Light flares") and docs/formats/boh-model.md ("Lights").

#include "assets/effects/effect_defs.h"
#include "assets/effects/surface_effects.h"
#include "game/race/car_light.h"
#include "game/race/lamp_grid.h"
#include "game/race/track_zones.h"
#include "game/race/weather.h"
#include "physics/collision_mesh.h"
#include "play/race_driver.h"
#include "scene/car/car_model.h"
#include "scene/car/ground_decal.h"
#include "scene/car/projected_shadow.h"
#include "scene/effects/effect_material.h"
#include "scene/effects/light_flares.h"
#include "scene/effects/particle_effect.h"
#include "scene/effects/skid_marks.h"
#include "scene/effects/sparks_effect.h"
#include "scene/track/track_model.h"

#include <array>
#include <memory>
#include <random>
#include <string>
#include <vector>

namespace play {

class CarVisuals {
public:
    // What the cars' effects share with the track's.
    struct Shared {
        gfx::Device& device;
        std::string installDir;
        const scene::TrackModel& track;
        scene::EffectMaterials& materials;
        const assets::EffectDefs& defs;
        scene::LightFlares& flares;
        const physics::CollisionMesh* ground = nullptr;
        // The wheels' smoke, sand and spray (split screen: none,
        // docs/formats/split-screen.md; the skid marks stay).
        bool wheelEffects = true;
    };
    // `driver` may be null (a car standing on a track: its flares only).
    // `cars`: the car models whose lights flare. `seed`: the arcade race
    // number (1 without one), for the neon colours and the marks' jitter.
    CarVisuals(const Shared& shared, const RaceDriver* driver, std::vector<const scene::CarModel*> cars,
               const game::WeatherPreset& weather, int seed);

    // This frame (`seconds` long): skid marks, tyre smoke, sparks and flare
    // positions; `wetness` is the road's (game::Weather).
    void update(float seconds, float wetness);
    // Outside a frame, before it: the projected shadows' silhouettes for
    // the cars near `eye` (with SHADOWS on). `widescreen`: the game's
    // widescreen setting, which narrows them.
    void renderShadows(const core::Vec3& eye, bool widescreen);
    // The SHADOWS option: YES adds the projected shadows to the decals.
    void setShadows(bool on) { shadows_ = on; }
    // Each car: its crash sparks (`explode_sparks`) in a burst, which holds
    // off the next crash, its sound too (docs/formats/effects.md, "Sparks").
    std::vector<bool> crashBursts() const;
    // A car whose decals, shadows, beam and nitro effects are not drawn (the
    // in-car view's own; -1: none).
    void setHidden(int car) { hidden_ = car; }
    // Skid marks, then each car's shadows, neon and headlight beam.
    void drawOnGround(gfx::Device& device, const core::Vec3& eye);
    // The tyre smoke and spray, the sparks, flakes and nitro flames.
    void drawParticles(gfx::Device& device, const scene::EffectFrame& frame);
    // How much spray car `i`'s wheels throw up, 0..1: the average of their
    // amounts.
    float spray(int i) const;

private:
    void createGroundDecals(int seed);
    void createSkidMarks(int seed);
    void createWheelSmoke();
    void createFlares();
    void createSparks();
    void driveSparks(float seconds, float wetness);
    void laySkidMarks();
    void driveWheelSmoke(float wetness);
    float puddleAt(const core::Vec3& p) const;  // the track's puddle map there, 0..1 (0 without one)
    // How far car `i` is drawn from where its physics is (between steps,
    // RaceSession::drawnPlacement): what moves its wheels' contact points
    // to the drawn tyres.
    core::Vec3 drawnShift(int i) const;
    void placeFlares();
    void drawGroundDecals(gfx::Device& device);
    // By day only: the game's night (two shadows from lamps) is not ported.
    std::vector<std::unique_ptr<scene::ProjectedShadow>> projectedShadows_;
    // At night a second shadow per car: the two fall from the two lamps of
    // the car's cell of lampGrid_ (the first takes projectedShadows_).
    std::vector<std::unique_ptr<scene::ProjectedShadow>> secondShadows_;
    game::LampGrid lampGrid_;
    // Each car's light level (game::CarLight), stepped a game frame (1/60 s)
    // at a time; the tunnels it reads.
    std::vector<game::CarLight> lights_;
    game::TrackZones zones_;
    float lightClock_ = 0.0f;
    void stepLights(float seconds);
    float shade(size_t car) const;  // its light level's shade (1 before the first step)

public:
    // A car's light level (game::CarLight) for its own lighting: by day only
    // (1 at night, and before the first step).
    float lightLevel(int car) const {
        if (shared_.track.night() || car < 0 || size_t(car) >= lights_.size()) return 1.0f;
        return lights_[size_t(car)].level();
    }

private:
    bool shadows_ = true;
    int hidden_ = -1;
    scene::GroundDecal::GroundQuery groundQuery() const;

    Shared shared_;
    const RaceDriver* driver_;
    std::vector<const scene::CarModel*> cars_;
    bool wet_ = false;
    // surfaceeffects.txt: the ground's surface id indexes it in file order.
    std::vector<assets::SurfaceEffects> surfaces_;

    // Each car's drop shadow and neon underglow and the neon's colour; at
    // night its headlight beam (null by day).
    std::vector<std::unique_ptr<scene::GroundDecal>> groundDecals_;
    std::vector<std::array<float, 3>> neonColours_;
    std::vector<std::unique_ptr<scene::GroundDecal>> headlightDecals_;
    // Each car's skid marks (dry races only).
    std::vector<std::unique_ptr<scene::SkidMarks>> skidMarks_;
    std::unique_ptr<scene::SkidMarkRenderer> skidRenderer_;
    // Each wheel's SKID smoke: the tarmac one
    // and the off-road one (sand and grass), the wheel's ground choosing.
    struct WheelSmoke {
        std::unique_ptr<scene::ParticleEffect> tarmac, offRoad;
    };
    std::vector<std::array<WheelSmoke, 4>> wheelSmoke_;
    // Each car's SPARKS effects (docs/formats/effects.md, "Sparks").
    struct CarSparks {
        std::unique_ptr<scene::SparksEffect> scrapeSparks, scrapeSmoke;
        std::unique_ptr<scene::SparksEffect> crashSparks, crashSmoke, flakes;
        std::array<std::unique_ptr<scene::SparksEffect>, 4> wheels;  // sand or spray
        std::array<std::unique_ptr<scene::SparksEffect>, 2> nitro;   // per exhaust
        std::array<float, 4> wheelAmount{};
        float nitroLevel = 0, nitroFade = 0;
        std::array<core::Mat4, 2> flame{};  // each exhaust's flame mesh this frame (scale, turn, offset)
        std::array<bool, 2> flameShown{};
        std::array<float, 2> flameU{};  // each flame's random size, new once a game frame
        float flameClock = 1;           // s since the last new size
        core::Vec3 hit;                 // the last body contact, in the car's space (cm)
        int crashes = 0;                // CarEffects::crashes() as last seen
    };
    std::vector<CarSparks> sparks_;
    std::minstd_rand flameRandom_{1};  // the flames' flicker (the game's rand())
    // The head- and brake-light flares, in the shared flare list.
    struct CarFlare {
        const scene::CarModel* car = nullptr;
        size_t node = 0;   // in the car model's flareNodes()
        size_t flare = 0;  // in the flare list
    };
    std::vector<CarFlare> flares_;
};

} // namespace play
