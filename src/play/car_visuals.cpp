#include "play/car_visuals.h"

#include "assets/car/car_defs.h"
#include "assets/effects/light_flare.h"
#include "core/game_files.h"
#include "core/log.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>

namespace play {

CarVisuals::CarVisuals(const Shared& shared, const RaceDriver* driver, std::vector<const scene::CarModel*> cars,
                       const game::WeatherPreset& weather, int seed)
    : shared_(shared), driver_(driver), cars_(std::move(cars)), wet_(weather.wet) {
    for (const auto& m : shared_.track.markers()) zones_.add(m.name, m.shape, m.transform);
    if (shared_.track.night()) lampGrid_ = game::LampGrid(shared_.track.lamps());
    core::GameFiles scripts(shared_.installDir);
    scripts.mount("scripts.dat");
    if (auto text = scripts.read("surfaceeffects.txt")) {
        surfaces_ = assets::parseSurfaceEffects(std::string(text->begin(), text->end()));
    }
    if (driver_) {
        createGroundDecals(seed);
        if (!wet_) createSkidMarks(seed);  // dry races only (effects.md, "Skid marks")
        if (shared_.wheelEffects) createWheelSmoke();
        createSparks();
    }
    createFlares();
}

void CarVisuals::update(float seconds, float wetness) {
    if (driver_) {
        stepLights(seconds);
        laySkidMarks();
        driveWheelSmoke(wetness);
        driveSparks(seconds, wetness);
    }
    placeFlares();
}

void CarVisuals::drawOnGround(gfx::Device& device, const core::Vec3& eye) {
    if (skidRenderer_) {
        std::vector<scene::SkidRibbon> ribbons;
        for (const auto& marks : skidMarks_) marks->ribbons(eye, ribbons);
        skidRenderer_->draw(ribbons);
    }
    drawGroundDecals(device);
}

void CarVisuals::drawParticles(gfx::Device& device, const scene::EffectFrame& frame) {
    for (auto& wheels : wheelSmoke_) {
        for (WheelSmoke& smoke : wheels) {
            if (smoke.tarmac) smoke.tarmac->draw(device, frame);
            if (smoke.offRoad) smoke.offRoad->draw(device, frame);
        }
    }
    auto draw = [&](const std::unique_ptr<scene::SparksEffect>& e) {
        if (e) e->draw(device, frame);
    };
    for (CarSparks& car : sparks_) {
        for (const auto* e : {&car.scrapeSparks, &car.scrapeSmoke, &car.crashSparks, &car.crashSmoke, &car.flakes}) {
            draw(*e);
        }
        for (const auto& e : car.wheels) draw(e);
        if (&car - sparks_.data() != hidden_) {
            for (const auto& e : car.nitro) draw(e);
        }
    }
    // The nitro flame meshes, where they show.
    for (size_t i = 0; i < sparks_.size() && driver_; ++i) {
        const scene::CarModel* model = driver_->model(int(i));
        if (!model || int(i) == hidden_) continue;
        const core::Mat4 placement = model->placement();
        for (int x = 0; x < 2; ++x) {
            if (!sparks_[i].flameShown[size_t(x)]) continue;
            for (gfx::DrawCall call : model->exhaustFlame(x)) {
                call.model = placement * call.model * sparks_[i].flame[size_t(x)];
                device.draw(call);
            }
        }
    }
}

// Shadows, neon and headlight beams ------------------------------------------

void CarVisuals::createGroundDecals(int seed) {
    // A car dressed by its race (game::arcadeLooks) has the look's neon;
    // otherwise the game fits neon to every car whose parts it randomises
    // (the AI's), in a colour picked from cardefs.txt's [NeonColour] list,
    // and the player's car has none here (GUESS).
    core::GameFiles scripts(shared_.installDir);
    scripts.mount("scripts.dat");
    std::vector<std::array<float, 3>> palette;
    if (auto cardefs = assets::readCarDefsText(scripts)) palette = assets::parseNeonColours(*cardefs);
    gfx::DrawCall shadow;  // Unlit ABlend, gen_shadow
    shadow.texture = shared_.materials.texture("gen_shadow", shadow.sampler);
    shadow.blend = gfx::BlendMode::AlphaBlend;
    shadow.shading = gfx::Shading::Unlit;
    shadow.doubleSided = true;
    gfx::DrawCall neon = shadow;  // Coloured Spec ABlend, additive, gen_neon
    neon.texture = shared_.materials.texture("gen_neon", neon.sampler);
    neon.blend = gfx::BlendMode::Additive;
    std::minstd_rand pick(uint32_t(std::max(1, seed)) * 7919u);
    for (int i = 0; i < driver_->session().carCount(); ++i) {
        const scene::CarModel* carModel = driver_->model(i);
        if (!carModel) {
            projectedShadows_.push_back(nullptr);
            secondShadows_.push_back(nullptr);
            groundDecals_.push_back(nullptr);
            neonColours_.push_back({});
            headlightDecals_.push_back(nullptr);
            continue;
        }
        const assets::CarLook* look = carModel->look();
        const bool hasNeon = look ? look->neon : i != driver_->session().playerIndex() && !palette.empty();
        gfx::DrawCall carNeon = neon;
        if (!hasNeon) carNeon.texture = 0;
        // One shadow by day (the sun's), two at night (the lamps').
        const bool night = shared_.track.night();
        projectedShadows_.push_back(carModel->hasCasters() ? std::make_unique<scene::ProjectedShadow>(shared_.device)
                                                           : nullptr);
        secondShadows_.push_back(
            carModel->hasCasters() && night ? std::make_unique<scene::ProjectedShadow>(shared_.device) : nullptr);
        const core::Vec3 lo = carModel->modelBoundsMin(), hi = carModel->modelBoundsMax();
        groundDecals_.push_back(std::make_unique<scene::GroundDecal>(
            shared_.device, scene::GroundDecal::shadowFootprint(lo, hi), shadow, carNeon));
        if (look) {
            neonColours_.push_back(
                {look->neonColour[0] * 255.0f, look->neonColour[1] * 255.0f, look->neonColour[2] * 255.0f});
        } else {
            neonColours_.push_back(hasNeon ? palette[pick() % palette.size()] : std::array<float, 3>{});
        }
        // At night, the headlights' pool of light ahead, made with the car: the
        // same kind of decal, no shadow, headlight_b added in its second slot
        // with v flipped (docs/formats/effects.md, "Car shadow and neon").
        if (shared_.track.night()) {
            gfx::DrawCall beam = neon;
            beam.texture = shared_.materials.texture("headlight_b", beam.sampler);
            headlightDecals_.push_back(std::make_unique<scene::GroundDecal>(
                shared_.device, scene::GroundDecal::headlightFootprint(lo, hi), gfx::DrawCall{}, beam, true));
        } else {
            headlightDecals_.push_back(nullptr);
        }
    }
}

scene::GroundDecal::GroundQuery CarVisuals::groundQuery() const {
    // The track's collision triangles whose extent overlaps the box.
    const physics::CollisionMesh* ground = shared_.ground;
    return [ground](float minX, float minZ, float maxX, float maxZ, std::vector<scene::GroundDecal::Triangle>& out) {
        if (!ground) return;
        std::vector<uint32_t> triangles, walls;
        ground->gather(minX, minZ, maxX, maxZ, triangles, walls);
        const auto& c = ground->data();
        for (uint32_t t : triangles) {
            const auto& tri = c.triangles[t];
            scene::GroundDecal::Triangle g;
            for (int k = 0; k < 3; ++k) {
                const auto& p = c.vertices[tri.vertices[size_t(k)]];
                g.corners[size_t(k)] = {p[0], p[1], p[2]};
            }
            g.normalY = tri.normal[1];
            out.push_back(g);
        }
    };
}

void CarVisuals::stepLights(float seconds) {
    // The game steps it once a frame at 60 frames a second, its pace per
    // step (docs/formats/effects.md, "The car's light level").
    const int cars = driver_->session().carCount();
    if (lights_.size() != size_t(cars)) {
        lights_.assign(size_t(cars), {});
        lightClock_ = 1.0f / 60.0f;  // read at once
    }
    lightClock_ += seconds;
    while (lightClock_ >= 1.0f / 60.0f) {
        lightClock_ -= 1.0f / 60.0f;
        for (int i = 0; i < cars; ++i) {
            const core::Mat4 p = driver_->placement(i);
            const core::Vec3 v = driver_->session().car(i).vehicle->velocity();  // m/s
            lights_[size_t(i)].tick(shared_.track.lightMap(), &zones_, {p.m[3], p.m[7], p.m[11]},
                                    100.0f * std::sqrt(core::dot(v, v)));
        }
    }
}

float CarVisuals::shade(size_t car) const {
    return car < lights_.size() ? lights_[car].shade() : 1.0f;
}

void CarVisuals::renderShadows(const core::Vec3& eye, bool widescreen) {
    // By day the sun's way (LightDirection1), as strong as the car's light
    // level over 0.7; at night from the two lamps of the car's cell, the
    // first as strong as that, the second at full strength, each fading
    // with the lamp's distance (docs/formats/effects.md, "Car shadow and
    // neon" and "Night shadows").
    const gfx::Atmosphere* atmosphere = shared_.track.atmosphere();
    const scene::GroundDecal::GroundQuery query = groundQuery();
    const bool night = shared_.track.night();
    for (size_t i = 0; driver_ && i < projectedShadows_.size(); ++i) {
        scene::ProjectedShadow* shadow = projectedShadows_[i].get();
        scene::ProjectedShadow* second = i < secondShadows_.size() ? secondShadows_[i].get() : nullptr;
        const scene::CarModel* model = driver_->model(int(i));
        if (!shadow || !model) continue;
        shadow->clear();
        if (second) second->clear();
        if (!shadows_ || int(i) == hidden_ || !atmosphere || !shadow->inRange(*model, eye)) continue;
        if (!night) {
            shadow->update(*model, atmosphere->lights[0].direction, shade(i), widescreen, query);
            continue;
        }
        const core::Mat4 p = driver_->placement(int(i));
        const core::Vec3 car{p.m[3], p.m[7], p.m[11]};
        const auto [nearest, next] = lampGrid_.lampsAt(car);
        if (nearest < 0) continue;
        const int lamps[2] = {nearest, next};
        scene::ProjectedShadow* shadows[2] = {shadow, second};
        for (int k = 0; k < 2; ++k) {
            if (!shadows[k]) continue;
            const core::Vec3 d = car - lampGrid_.lamps()[size_t(lamps[k])];
            const float fade = std::max(2.0f - 0.001f * std::sqrt(d.x * d.x + d.z * d.z), 0.0f);
            const core::Vec3 way = d * (1.0f / (std::sqrt(core::dot(d, d)) + 1e-6f));
            shadows[k]->update(*model, way, (k == 0 ? shade(i) : 1.0f) * fade, widescreen, query);
        }
    }
}

void CarVisuals::drawGroundDecals(gfx::Device& device) {
    // Each frame: the shadow and neon, then the headlight beam (docs/formats/effects.md,
    // "Car shadow and neon"). The car an in-car view hides keeps its beam
    // (the game's flag for it is never read).
    const scene::GroundDecal::GroundQuery query = groundQuery();
    for (size_t i = 0; driver_ && i < groundDecals_.size(); ++i) {
        scene::GroundDecal* decal = groundDecals_[i].get();
        if (!decal) continue;
        const bool hidden = int(i) == hidden_;
        const core::Mat4 placement = driver_->placement(int(i));
        // The projected shadow first, as the game's list has it.
        if (!hidden && i < projectedShadows_.size() && projectedShadows_[i] && shadows_)
            projectedShadows_[i]->draw(device);
        if (!hidden && i < secondShadows_.size() && secondShadows_[i] && shadows_) secondShadows_[i]->draw(device);
        decal->update(placement, query);
        if (!hidden && decal->hasNeon()) {
            // Full colour at night; by day x (0.4 - 0.1 s), s the car's light
            // level over 0.7; off as the car tilts past up.y = 0.75; alpha 0x80.
            const float day = shared_.track.night() ? 1.0f : 0.4f - 0.1f * shade(i);
            const float tilt = std::clamp(4.0f * (1.0f - placement.m[5]), 0.0f, 1.0f);
            float rgba[4] = {0, 0, 0, 128};
            for (int k = 0; k < 3; ++k) {
                rgba[k] = std::trunc(std::trunc(neonColours_[i][size_t(k)] * day) * (1.0f - tilt));
            }
            // Damage (docs/formats/damage.md): a damaged neon is off one game
            // frame in four at random, a destroyed one off. The draw here
            // hashes the race step and the car (the game's rand() % 4).
            const game::CarDamage& damage = driver_->session().car(int(i)).damage;
            const uint32_t step = uint32_t(driver_->session().steps());
            const uint32_t hash = (step * 2654435761u) ^ (uint32_t(i) * 40503u);
            if (damage.neonGone() || (damage.neonDamaged() && (hash >> 16) % 4 == 0)) rgba[0] = rgba[1] = rgba[2] = 0;
            decal->setNeonColour(rgba);
        }
        if (!hidden) decal->draw(device);
        // The beam goes with broken headlights (docs/formats/damage.md).
        const bool lit = !driver_->session().car(int(i)).damage.headlightsBroken();
        if (scene::GroundDecal* beam = headlightDecals_[i].get(); beam && lit) {
            beam->update(placement, query);
            const float colour[4] = {0x62, 0x60, 0x7c, 0xff};  // 0xff62607c
            beam->setNeonColour(colour);
            beam->draw(device);
        }
    }
}

// Skid marks -----------------------------------------------------------------

void CarVisuals::createSkidMarks(int seed) {
    const assets::EffectDef* tarmac = shared_.defs.find("tracks_tarmac");
    if (!tarmac || tarmac->baseType != "TRACKS") {
        core::logWarning("no tracks_tarmac effect: no skid marks");
        return;
    }
    // A ground's marks: its record's TRACKS effect.
    auto definitionFor = [this](int surface) -> const assets::EffectDef* {
        if (surface < 0 || size_t(surface) >= surfaces_.size()) return nullptr;
        const auto it = surfaces_[size_t(surface)].effects.find("TRACKS");
        if (it == surfaces_[size_t(surface)].effects.end()) return nullptr;
        const assets::EffectDef* def = shared_.defs.find(it->second);
        return def && def->baseType == "TRACKS" ? def : nullptr;
    };
    const int cars = driver_->session().carCount();
    for (int i = 0; i < cars; ++i) {
        skidMarks_.push_back(
            std::make_unique<scene::SkidMarks>(*tarmac, definitionFor, cars, uint32_t(seed) * 31u + uint32_t(i)));
    }
    skidRenderer_ = std::make_unique<scene::SkidMarkRenderer>(shared_.device, shared_.materials);
}

void CarVisuals::laySkidMarks() {
    // Per frame, from each car's wheels as the car's effects see them
    // (docs/formats/effects.md, "Skid marks").
    for (size_t i = 0; i < skidMarks_.size(); ++i) {
        const game::RaceSession::Car& car = driver_->session().car(int(i));
        // Laid where the drawn car's tyres are, not a physics step ahead.
        const core::Vec3 shift = drawnShift(int(i));
        std::array<scene::SkidMarks::Wheel, 4> wheels;
        for (size_t w = 0; w < 4; ++w) {
            const game::CarEffects::Wheel& from = car.effects.wheels()[w];
            wheels[w] = {from.contact, from.surface, from.point + shift, from.spin, from.slide};
        }
        skidMarks_[i]->update(wheels);
    }
}

std::vector<bool> CarVisuals::crashBursts() const {
    std::vector<bool> out;
    for (const CarSparks& s : sparks_) out.push_back(s.crashSparks && s.crashSparks->bursting());
    return out;
}

core::Vec3 CarVisuals::drawnShift(int i) const {
    const core::Mat4 drawn = driver_->placement(i);
    const core::Mat4 physics = driver_->session().car(i).vehicle->placement();
    return {drawn.m[3] - physics.m[3], drawn.m[7] - physics.m[7], drawn.m[11] - physics.m[11]};
}

float CarVisuals::puddleAt(const core::Vec3& p) const {
    const assets::ByteMap* map = shared_.track.puddles();
    return map ? map->sample(p.x, p.z) : 0.0f;
}

float CarVisuals::spray(int i) const {
    if (i < 0 || size_t(i) >= sparks_.size()) return 0.0f;
    float sum = 0.0f;
    for (float a : sparks_[size_t(i)].wheelAmount) sum += 0.25f * std::clamp(a, 0.0f, 1.0f);
    return sum;
}

// Tyre smoke and spray -------------------------------------------------------

void CarVisuals::createWheelSmoke() {
    // Per wheel the SKID effects of surfaceeffects.txt's TARMAC and SAND
    // records (the wet ones in the wet); grass uses sand's.
    const size_t first = wet_ ? 3 : 0;
    auto skidOf = [&](size_t record) -> const assets::EffectDef* {
        if (record >= surfaces_.size()) return nullptr;
        const auto it = surfaces_[record].effects.find("SKID");
        return it == surfaces_[record].effects.end() ? nullptr : shared_.defs.find(it->second);
    };
    const assets::EffectDef* tarmac = skidOf(first);
    const assets::EffectDef* offRoad = skidOf(first + 1);
    const physics::CollisionMesh* ground = shared_.ground;
    scene::EffectContext context{shared_.device, shared_.materials, [ground](float x, float z, float fromY, float& y) {
                                     return ground && ground->groundHeight(x, z, fromY, y);
                                 }};
    for (int i = 0; i < driver_->session().carCount(); ++i) {
        std::array<WheelSmoke, 4> wheels;
        for (WheelSmoke& w : wheels) {
            // Made, then set to 0 (the class starts at 1).
            if (tarmac && (w.tarmac = scene::createEffect(*tarmac, context))) w.tarmac->setAmount(0.0f);
            if (offRoad && (w.offRoad = scene::createEffect(*offRoad, context))) w.offRoad->setAmount(0.0f);
        }
        wheelSmoke_.push_back(std::move(wheels));
    }
}

void CarVisuals::driveWheelSmoke(float wetness) {
    // Each frame each wheel's smoke follows the
    // wheel's ground, 25 cm under its contact point, moving with the car
    // (the effects are attached to it). Dry: the slide and spin x 0.4 (1.0
    // in Cruise). Wet: the speed and the road's wetness, as spray.
    // Cruise is the game's own name for Show Off (its routes and zones).
    const float scale = game::CarEffects::wheelFactor(driver_->session().showOff());
    for (size_t i = 0; i < wheelSmoke_.size(); ++i) {
        const game::RaceSession::Car& car = driver_->session().car(int(i));
        const core::Vec3 velocity = car.vehicle->velocity() * 100.0f;  // cm/s
        for (size_t w = 0; w < 4; ++w) {
            WheelSmoke& smoke = wheelSmoke_[i][w];
            const game::CarEffects::Wheel& wheel = car.effects.wheels()[w];
            scene::ParticleEffect* current = wheel.surface == 0 ? smoke.tarmac.get() : smoke.offRoad.get();
            scene::ParticleEffect* other = wheel.surface == 0 ? smoke.offRoad.get() : smoke.tarmac.get();
            if (other) other->setAmount(0.0f);
            if (!current) continue;
            if (!wheel.contact) {
                current->setAmount(0.0f);
                continue;
            }
            float a;
            if (!wet_) {
                // Plus the car's crash value: 50 after a crash that dented
                // it, so every wheel on the ground smokes fully until the
                // body is free.
                a = std::clamp((car.crash + wheel.slide + wheel.spin) * scale, 0.0f, 1.0f);
            } else {
                // (0.05 + the puddle map under the wheel) x 0.04 x wetness x speed.
                const float speed = std::sqrt(core::dot(velocity, velocity)) * 0.01f;  // m/s
                a = std::clamp((0.05f + puddleAt(wheel.point)) * 0.04f * wetness * speed, 0.0f, 1.0f);
            }
            current->setEmitter(wheel.point + drawnShift(int(i)) - core::Vec3{0, 25, 0}, velocity);
            current->setAmount(a);
        }
    }
}

// Sparks, flakes, wheel sand and nitro flames ---

void CarVisuals::createSparks() {
    const physics::CollisionMesh* ground = shared_.ground;
    scene::EffectContext context{shared_.device, shared_.materials, [ground](float x, float z, float fromY, float& y) {
                                     return ground && ground->groundHeight(x, z, fromY, y);
                                 }};
    auto make = [&](const std::string& name) -> std::unique_ptr<scene::SparksEffect> {
        const assets::EffectDef* def = shared_.defs.find(name);
        if (!def || def->baseType != "SPARKS") return nullptr;
        auto effect = std::make_unique<scene::SparksEffect>(*def, context);
        effect->setAmount(0.0f);
        return effect;
    };
    // The scrape sparks and the flakes come from TARMAC_DRY's record
    // whatever the ground and weather (the game reads record 0 only).
    auto column = [&](const char* kind, const char* fallback) {
        if (surfaces_.empty()) return std::string(fallback);
        const auto it = surfaces_[0].effects.find(kind);
        return it == surfaces_[0].effects.end() ? std::string(fallback) : it->second;
    };
    for (int i = 0; i < driver_->session().carCount(); ++i) {
        CarSparks car;
        car.scrapeSparks = make(column("SPARKS", "chassis_sparks"));
        car.scrapeSmoke = make("chassis_smoke");
        car.crashSparks = make("explode_sparks");
        car.crashSmoke = make("explode_smoke");
        car.flakes = make(column("FLAKES", "chassis_flakes"));
        for (auto& w : car.wheels) w = shared_.wheelEffects ? make(wet_ ? "wheel_spray" : "wheel_sand") : nullptr;
        // A nitro flame per exhaust, in the car's paint: each channel at
        // least 96, alpha 191 fading to 0, made with the car's effects.
        if (const scene::CarModel* model = driver_->model(i)) {
            const float* paint = model->bodyColour();
            std::array<float, 4> start{}, end{};
            for (int c = 0; c < 3; ++c) {
                start[size_t(c)] = end[size_t(c)] = std::max(96.0f, std::trunc(paint[c] * 255.0f));
            }
            start[3] = 191.0f;
            for (int e = 0; e < 2; ++e) {
                if (!model->exhaust(e)) continue;
                car.nitro[size_t(e)] = make("nitro");
                if (car.nitro[size_t(e)]) car.nitro[size_t(e)]->setColours(start, end);
            }
        }
        sparks_.push_back(std::move(car));
    }
}

void CarVisuals::driveSparks(float seconds, float wetness) {
    // Every frame: the body's contacts, the wheels and the exhaust flames
    // (docs/formats/effects.md, "Sparks").
    constexpr float kPi = 3.14159265f;
    for (size_t i = 0; i < sparks_.size(); ++i) {
        CarSparks& s = sparks_[i];
        const game::RaceSession::Car& car = driver_->session().car(int(i));
        const physics::Vehicle& vehicle = *car.vehicle;
        const core::Mat4 placement = driver_->placement(int(i));
        const core::Vec3 velocity = vehicle.velocity() * 100.0f;  // cm/s
        const scene::CarModel* model = driver_->model(int(i));

        // Scrapes and crashes: at the last body contact, which moves with the
        // car; the sparks and smoke follow the scrape level, a crash fires
        // the explosion and flakes when the last one is over.
        const bool touching = car.effects.crashes() != s.crashes;
        s.crashes = car.effects.crashes();
        if (touching) {
            // Into the car's space (its placement is a rotation and a move).
            const core::Vec3 d =
                car.effects.crashPoint() * 100.0f - core::Vec3{placement.m[3], placement.m[7], placement.m[11]};
            s.hit = {d.x * placement.m[0] + d.y * placement.m[4] + d.z * placement.m[8],
                     d.x * placement.m[1] + d.y * placement.m[5] + d.z * placement.m[9],
                     d.x * placement.m[2] + d.y * placement.m[6] + d.z * placement.m[10]};
        }
        const core::Vec3 hit = placement.transformPoint(s.hit);
        const float level = car.effects.scrapeLevel();
        for (scene::SparksEffect* e : {s.scrapeSparks.get(), s.scrapeSmoke.get()}) {
            if (!e) continue;
            if (touching) {
                e->setAmount(level);  // the kick from last frame's velocity, as the game
                e->setEmitter(hit, velocity);
            } else {
                e->setEmitter(hit, velocity);
                e->setAmount(level);
            }
        }
        if (s.crashSparks && !s.crashSparks->bursting()) {
            const float x = touching ? car.effects.crashAmount() : 0.0f;
            for (scene::SparksEffect* e : {s.crashSparks.get(), s.crashSmoke.get(), s.flakes.get()}) {
                if (!e) continue;
                e->setAmount(x);
                if (touching) e->setEmitter(hit, velocity);
            }
        }

        // The wheels: sand on dry sand, by the wheel's spin and speed; spray
        // in the wet, by the car's speed and the road's wetness. 25 cm under
        // the wheel's node.
        const float speed = std::sqrt(core::dot(velocity, velocity));  // cm/s
        for (size_t w = 0; w < 4 && model; ++w) {
            scene::SparksEffect* e = s.wheels[w].get();
            if (!e) continue;
            const game::CarEffects::Wheel& wheel = car.effects.wheels()[w];
            float& a = s.wheelAmount[w];
            a = std::max(a - 0.05f * seconds * 60.0f, 0.0f);  // 0.05 a game frame (1/60 s)
            if (!wet_ && wheel.surface == 1) {
                const float spin = std::fabs(vehicle.wheelInfo(int(w)).spin);
                // (the game uses the wheel node's own speed; the car's here)
                a = std::clamp(0.01f * spin + 0.0008f * speed, 0.0f, 1.0f);
            }
            if (!wheel.contact) continue;
            if (wet_) {
                // (0.05 + the puddle map under the wheel) x 0.04 x wetness x speed.
                const float spray = (0.05f + puddleAt(wheel.point)) * 0.04f * wetness * speed * 0.01f;
                if (spray > 0.01f) a = 0.3f + spray;
            }
            e->setAmount(a);
            e->setEmitter(placement.transformPoint(model->wheelRest(int(w)) - core::Vec3{0, 25, 0}), velocity);
        }

        // Nitro: a flame 30 cm behind each exhaust while the nitro fires, by
        // the engine's speed; it fades in at 3 a second and dies at 4 a
        // second per exhaust.
        const float engine = vehicle.rpm() * 2.0f * kPi / 60.0f;  // rad/s
        if (vehicle.nitroOn()) s.nitroLevel = std::clamp((engine - 160.0f) * 0.002f, 0.0f, 1.0f);
        // The flames take a new random size once a game frame (1/60 s),
        // whatever the display's rate.
        s.flameClock += seconds;
        const bool newFlameSize = s.flameClock >= 1.0f / 60.0f;
        if (newFlameSize) s.flameClock = std::fmod(s.flameClock, 1.0f / 60.0f);
        for (int x = 0; x < 2 && model; ++x) {
            scene::SparksEffect* e = s.nitro[size_t(x)].get();
            if (!e) continue;
            if (s.nitroLevel <= 0.005f) {
                s.nitroFade = 0.0f;
                e->setAmount(0.0f);
                s.flameShown[size_t(x)] = false;
                continue;
            }
            const core::Mat4 node = placement * *model->exhaust(x);
            e->setAmount(s.nitroLevel * s.nitroFade);
            e->setEmitter(node.transformPoint({0, 0, -30}), velocity);
            s.nitroFade = std::min(s.nitroFade + 3.0f * seconds, 1.0f);
            // The flame mesh, flickering: width (2u + 0.007) x fade, length
            // (0.01 x level + 3u) x fade backwards, turned 45 degrees about
            // the exhaust's axis, 35 cm behind it (u a random number, new
            // each game frame).
            if (newFlameSize) {
                s.flameU[size_t(x)] =
                    float(flameRandom_() - flameRandom_.min()) / float(flameRandom_.max() - flameRandom_.min());
            }
            const float u = s.flameU[size_t(x)];
            const float width = (2.0f * u + 0.007f) * s.nitroFade;
            const float length = (0.01f * s.nitroLevel + 3.0f * u) * s.nitroFade;
            const float c = 0.70710678f;                                   // cos and sin of 45 degrees
            s.flame[size_t(x)] = core::Mat4{{c * width, -c * width, 0, 0,  //
                                             c * width, c * width, 0, 0,   //
                                             0, 0, -length, -35.0f,        //
                                             0, 0, 0, 1}};
            s.flameShown[size_t(x)] = true;
            s.nitroLevel -= 4.0f * seconds;
        }
    }
}

// Light flares ---------------------------------------------------------------

void CarVisuals::createFlares() {
    for (const scene::CarModel* model : cars_) {
        if (!model) continue;
        const auto& nodes = model->flareNodes();
        for (size_t n = 0; n < nodes.size(); ++n) {
            const auto desc = assets::parseLightFlare(nodes[n].keys, wet_);
            if (!desc) continue;
            flares_.push_back({model, n, shared_.flares.add(*desc, model->placement() * nodes[n].local)});
        }
    }
}

void CarVisuals::placeFlares() {
    // Each frame the car switches its flares with its lights (boh-model.md, "Lights");
    // they move with the car.
    for (const CarFlare& f : flares_) {
        const scene::CarModel::FlareNode& node = f.car->flareNodes()[f.node];
        shared_.flares.place(f.flare, f.car->placement() * node.local);
        shared_.flares.enable(f.flare, f.car->lightOn(node.light));
    }
}

} // namespace play
