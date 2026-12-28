// Tests for game::RaceSession, RouteLine and the AI drivers, on an oval
// drawn on flat ground, and for the arcade races parser.

#include "assets/car/car_defs.h"
#include "assets/frontend/arcade_races.h"
#include "assets/frontend/crews.h"
#include "assets/frontend/high_scores.h"
#include "core/byte_reader.h"
#include "game/ai/ai_temperament.h"
#include "game/audio/car_sounds.h"
#include "game/audio/engine_sound.h"
#include "game/camera/camera_lens.h"
#include "game/camera/chase_camera.h"
#include "game/camera/track_intro.h"
#include "game/camera/tv_camera.h"
#include "game/career/test_drive_scene.h"
#include "game/hud/accessibility.h"
#include "game/hud/race_hud.h"
#include "game/race/car_value.h"
#include "game/race/car_wear.h"
#include "game/race/championship.h"
#include "game/race/crew_speech.h"
#include "game/race/elimination.h"
#include "game/race/fitted_parts.h"
#include "game/race/force_feedback.h"
#include "game/race/loading_tips.h"
#include "game/race/player_input.h"
#include "game/race/race_session.h"
#include "game/race/replay.h"
#include "game/race/track_zones.h"
#include "game/race/weather.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

// The same 350Z-like car as vehicle_test.
assets::CarDynamics makeCar() {
    assets::CarDynamics car;
    car.isCar = true;
    car.mass = 1515;
    car.inertia = {0.9f, 1.0f, 0.8f};
    car.centreOfGravity = {0, 0.32f, 0.13f};
    car.frontWeightDistribution = 0.5f;
    car.localGravity = 1.5f;
    car.torqueCurveRpm = {1000, 2000, 3000, 3800, 4800, 5800, 6700, 7700};
    car.torqueCurveFactor = {0.75f, 0.85f, 0.93f, 0.98f, 1.0f, 0.95f, 0.7f, 0.0f};
    car.maxTorque = 371;
    car.reverseGearRatio = -3.466f;
    car.forwardGearRatios = {3.794f, 2.324f, 1.624f, 1.271f, 1.0f, 0.874f};
    car.engineInertia = 1.4f;
    car.powerRangeMax = 5800;
    car.steeringFactor = 1.5f;
    car.abs = car.asr = true;
    car.asrFactor = 0.97f;
    const float x[4] = {-73.4f, 73.4f, -73.1f, 73.1f}, z[4] = {134.5f, 134.5f, -111.5f, -111.5f};
    for (int i = 0; i < 4; ++i) {
        assets::DynamicsCollider ray;
        ray.kind = assets::DynamicsCollider::Kind::Line;
        ray.id = i;
        ray.point = {x[i], 45.0f, z[i]};
        ray.end = {x[i], i < 2 ? -6.7f : -8.3f, z[i]};
        car.colliders.push_back(ray);
        assets::DynamicsContact c;
        c.kind = assets::DynamicsContact::Kind::Tyre;
        c.id = i;
        c.maxCompression = i < 2 ? 0.16f : 0.18f;
        c.mu = 2.8f;
        c.stiffness = i < 2 ? 50000.0f : 40000.0f;
        c.dampingRatio = 0.45f;
        c.lateralStiffness = c.longitudinalStiffness = 30000;
        c.lateralMu = c.longitudinalMu = 2.5f;
        c.magicB = 0.714f;
        c.magicC = 1.7f;
        c.magicD = 1.0f;
        c.magicE = -0.2f;
        car.contacts.push_back(c);
        assets::DynamicsWheel w;
        w.id = i;
        w.radius = i < 2 ? 0.3284f : 0.3334f;
        w.finalDrive = 3.538f;
        w.inertia = 0.6f;
        w.maxSteerAngle = i < 2 ? 0.6f : 0.0f;
        w.brakeMu = i < 2 ? 4500.0f : 4000.0f;
        w.handbrakeMu = i < 2 ? 0.0f : 10000.0f;
        w.axleMu = 10;
        w.drive = i < 2 ? 0 : 1;
        car.wheels.push_back(w);
    }
    return car;
}

physics::CollisionMesh makeGround() {
    assets::TrackCollision c;
    c.surfaces.resize(1);
    c.vertices = {{-200000, 0, -200000}, {200000, 0, -200000}, {200000, 0, 200000}, {-200000, 0, 200000}};
    assets::CollisionTriangle a, b;
    a.vertices = {0, 2, 1};
    b.vertices = {0, 3, 2};
    a.normal = b.normal = {0, 1, 0};
    c.triangles = {a, b};
    return physics::CollisionMesh(c, 20000.0f);
}

// A stadium: two 150 m straights joined by 40 m radius bends, clockwise
// seen from above, starting on the first straight heading +z.
assets::RouteSpline makeRoute() {
    assets::RouteSpline r;
    std::vector<assets::SplinePoint> line;
    auto add = [&](float x, float z) {
        assets::SplinePoint p;
        p.position[0] = x * 100.0f;
        p.position[2] = z * 100.0f;
        line.push_back(p);
    };
    const float pi = 3.14159265f;
    for (int i = 0; i <= 15; ++i) add(0, -75.0f + 10.0f * float(i));
    for (int i = 1; i < 16; ++i) {  // bend round to x = 80 (centre 40, 75)
        const float a = pi * float(i) / 16.0f;
        add(40.0f - 40.0f * std::cos(a), 75.0f + 40.0f * std::sin(a));
    }
    for (int i = 0; i <= 15; ++i) add(80, 75.0f - 10.0f * float(i));
    for (int i = 1; i < 16; ++i) {
        const float a = pi * float(i) / 16.0f;
        add(40.0f + 40.0f * std::cos(a), -75.0f - 40.0f * std::sin(a));
    }
    r.splines["FAST"] = line;
    for (int i = 0; i < 2; ++i) {
        assets::GridPoint g;
        g.position[0] = (i == 0 ? 2.5f : -2.5f) * 100.0f;
        g.position[2] = (-85.0f - 8.0f * float(i)) * 100.0f;
        r.grid.push_back(g);
    }
    return r;
}

// Records what the race HUD writes.
struct FakeHudWindow : game::HudWindow {
    std::map<std::string, std::string> text;
    std::map<std::string, bool> visible;
    std::map<std::string, float> value;
    std::vector<std::string> textures;  // every texture set, in order
    bool has(const std::string&) const override { return true; }
    void setText(const std::string& id, const std::string& t) override { text[id] = t; }
    void setVisible(const std::string& id, bool v) override { visible[id] = v; }
    void setValue(const std::string& id, float v) override { value[id] = v; }
    void setTexture(const std::string&, const std::string& t) override { textures.push_back(t); }
    void setColour(const std::string&, const float*) override {}
    void setTextColour(const std::string&, const float*) override {}
    void setNeedleColour(const std::string&, const float*) override {}
    void setAlpha(const std::string&, float) override {}
    void setRect(const std::string&, float, float, float, float) override {}
    void setUVs(const std::string&, float, float, float, float) override {}
    void addBox(const std::string&, float, float, float, float, const std::string&) override {}
    void setFixedWidth(const std::string&, float) override {}
    void setMenuItems(const std::string&, std::vector<std::string>) override {}
    void setSelected(const std::string&, int) override {}
};

} // namespace

// The force feedback's formulas (docs/formats/force-feedback.md).
// The lens past 16:9: as the game's at 16:9, widened at the same vertical angle.
void testWideLens() {
    using game::CameraLens;
    const CameraLens plain = CameraLens::of(1.0f, 1280, 720, true);
    const CameraLens same = CameraLens::of(1.0f, 1280, 720, true, CameraLens::widening(1280, 720, 16.0f / 9.0f));
    check(same.horizontal == plain.horizontal && same.vertical == plain.vertical, "wide lens: 16:9 unchanged");
    const float widen = CameraLens::widening(2520, 1080, 16.0f / 9.0f);
    check(std::fabs(widen - 1.3125f) < 1e-4f, "wide lens: 21:9 is 1.3125 times 16:9");
    const CameraLens wide = CameraLens::of(1.0f, 2520, 1080, true, widen);
    check(std::fabs(wide.vertical - plain.vertical) < 1e-5f, "wide lens: the 16:9 vertical angle kept");
    check(std::fabs(std::tan(wide.horizontal * 0.5f) - std::tan(plain.horizontal * 0.5f) * widen) < 1e-5f,
          "wide lens: widened across");
    check(CameraLens::widening(1280, 1024, 16.0f / 9.0f) == 1.0f, "wide lens: narrower screens not widened");
}

void testCrewSpeech() {
    // docs/formats/audio-banks.md, "Race speech".
    using S = game::CrewSpeech;
    // config/speech.toml holds the game's line tables.
    const S::Lines l = S::loadLines(), game;
    check(l.placeGained == game.placeGained && l.placeLost == game.placeLost && l.steady == game.steady &&
              l.wallKnock == game.wallKnock && l.rivalPassedByPlayer == game.rivalPassedByPlayer &&
              l.mateBase == game.mateBase && l.steering == game.steering && l.passedPlayer == game.passedPlayer,
          "crew speech: config/speech.toml is the game's tables");
    S speech({{1, 1}}, 0);  // one crew mate (voice 1: crw_suez), no rival
    speech.carCount = 4;
    std::vector<S::Car> cars(1);
    S::Car none;
    S::Player player;
    player.known = true;
    player.place = 4;
    cars[0].place = 3;
    cars[0].lapsStarted = 1;
    // Nothing for the first 5 s (the cooldown), then the place: 3rd first
    // seen counts as gained (entry 128 + 35 + line 5).
    int said = -1;
    for (int i = 0; i < 290 && said < 0; ++i) said = speech.tick(1.0f / 60.0f, cars, none, player);
    check(said == -1, "crew speech: silent for the first 5 s");
    for (int i = 0; i < 30 && said < 0; ++i) said = speech.tick(1.0f / 60.0f, cars, none, player);
    check(said == 128 + 35 + 5, "crew speech: a mate's place, 3rd gained");
    // The first mode change is swallowed; the next one speaks.
    for (int i = 0; i < 200; ++i) speech.tick(1.0f / 60.0f, cars, none, player);
    cars[0].mode = 2;
    said = speech.tick(1.0f / 60.0f, cars, none, player);
    check(said == -1, "crew speech: the first mode change swallowed");
    for (int i = 0; i < 200; ++i) speech.tick(1.0f / 60.0f, cars, none, player);
    cars[0].mode = 0;
    said = speech.tick(1.0f / 60.0f, cars, none, player);
    check(said == 128 + 35 + 19, "crew speech: easing off");
    // A hard knock against a wall, spoken once and cleared.
    for (int i = 0; i < 200; ++i) speech.tick(1.0f / 60.0f, cars, none, player);
    cars[0].wallMark = 2;
    said = speech.tick(1.0f / 60.0f, cars, none, player);
    check(said == 128 + 35 + 12 && cars[0].wallMark == 0, "crew speech: a hard wall knock, the mark cleared");
    // The rival (crew 1, T.K.): passing the player, then its finish.
    S rival({}, 1);
    S::Car r;
    r.lapsStarted = 1;
    r.place = 3;
    std::vector<S::Car> noMates;
    for (int i = 0; i < 400; ++i) rival.tick(1.0f / 60.0f, noMates, r, player);  // its first place seen, swallowed
    r.place = 2;
    r.playerBehind = true;
    said = rival.tick(1.0f / 60.0f, noMates, r, player);
    check(said == 1 || said == 3 || said == 7 || said == 9, "crew speech: the rival passes the player");
    r.finished = true;
    said = rival.tick(1.0f / 60.0f, noMates, r, player);
    check(said == 4 || said == 10, "crew speech: the rival finishes ahead of the player");
}

void testCrewOrders() {
    // docs/formats/opponents.md, "Driver modes": a crew mate (a generic
    // driver) keeps its mode; orders move it, a forced ease-off holds mode 0.
    game::Dice dice(1);
    game::DriverMode m;
    m.start(false, dice);
    check(m.mode() == 1, "crew orders: a crew mate starts steady");
    m.order(1, 2);
    m.order(1, 2);
    check(m.mode() == 2, "crew orders: up to attacking, capped");
    m.order(-1, 2);
    m.order(-1, 2);
    m.order(-1, 2);
    check(m.mode() == 0, "crew orders: down to easing off, floored");
    m.order(1, 2);
    game::DriverMode::Input in;
    m.startEaseOff(1);
    for (int i = 0; i < 60; ++i) m.update(in, 1.0f / 60.0f);
    check(m.mode() == 0, "crew orders: a forced ease-off");
    m.order(1, 2);
    check(m.mode() == 1, "crew orders: an order ends the ease-off");
    in.teammateBehind = true;
    m.order(-1, 2);
    m.update(in, 1.0f / 60.0f);
    for (int i = 0; i < 9 * 60; ++i) m.update(in, 1.0f / 60.0f);
    in.teammateBehind = false;
    for (int i = 0; i < 2 * 60; ++i) m.update(in, 1.0f / 60.0f);
    check(m.mode() == 0, "crew orders: a teammate close behind: eases off (and stays in mode 0)");
}

void testForceFeedback() {
    game::FeedbackCar car;
    car.contact = {true, true, true, true};
    // Level, gripping, default strength: K = 1.
    check(std::fabs(game::feedbackScale(car, 0.5f) - 1.0f) < 1e-6f, "force feedback: K is 1 on a level, gripping car");
    car.spin[0] = car.spin[1] = 1.0f;
    check(std::fabs(game::feedbackScale(car, 0.5f) - 0.5f) < 1e-6f, "the front wheels spinning halve it");
    car.spin = {};
    game::WheelFeedback wheel;
    car.speed = 4.0f;
    game::WheelEffects e = wheel.update(car, 0.5f, 1.0f / 60.0f);
    check(std::fabs(e.springCoefficient - 0.375f) < 1e-4f && std::fabs(e.springSaturation - 0.05f) < 1e-4f &&
              std::fabs(e.damper - 0.28f) < 1e-4f && !e.rumble && !e.airborne &&
              e.jolt == game::WheelEffects::Jolt::None,
          "the spring (937.5 v, 125 K v) and the damper (3.5 (20 - v) x 50 K) at 4 m/s");
    car.surface[1] = 1;
    car.speed = 10.0f;
    e = wheel.update(car, 0.5f, 1.0f / 60.0f);
    check(e.rumble && std::fabs(e.rumbleMagnitude - 0.3f) < 1e-4f && e.rumblePeriodMs == 110.0f &&
              std::fabs(e.damper - 0.175f) < 1e-4f,
          "off tarmac: the triangle rumble, 3000 K, 200 - 9 v ms");
    car.crash = 50.0f;
    car.crashDirection = {1.0f, 0.0f, 0.0f};
    e = wheel.update(car, 0.5f, 1.0f / 60.0f);
    check(e.jolt == game::WheelEffects::Jolt::Side && e.joltMagnitude == 1.0f, "a crash from the right: a side jolt");
    car.contact[0] = car.contact[1] = false;
    check(wheel.update(car, 0.5f, 1.0f / 60.0f).airborne, "both front wheels off: airborne");
    game::PadRumbleRules rules;
    game::PadCar pad;
    pad.averageSlide = 0.6f;
    pad.crash = 50.0f;
    game::PadRumble r = rules.step(pad, 1.0f / 60.0f);
    check(r.high == 0.6f && r.low == 1.0f, "a pad: the slide on one motor, the crash on the other");
    // An Extreme Nitrous race's nitro a fifth; a jolt off the road full.
    game::PadCar nitro;
    nitro.nitro = nitro.extremeNitro = true;
    r = rules.step(nitro, 1.0f / 60.0f);
    game::PadCar sand;
    sand.joltChance = 0.067f;
    sand.jolt = true;
    const game::PadRumble j = rules.step(sand, 1.0f / 60.0f);
    check(r.low == 0.2f && r.high == 0.2f && j.low == 1.0f && std::fabs(j.high - 0.067f) < 1e-6f,
          "a pad: Extreme Nitrous at 0.2, an off-road jolt");
    // A damaged steering's pulse: off for 1.5 s, then on, by speed.
    game::PadRumbleRules pulse;
    game::PadCar damaged;
    damaged.steeringDamaged = true;
    damaged.forwardSpeed = 20.0f;
    float first = -1.0f, later = -1.0f;
    for (int i = 0; i < 120; ++i) {
        const float low = pulse.step(damaged, 1.0f / 60.0f).low;
        if (i == 10) first = low;
        if (i == 100) later = low;
    }
    check(first == 0.0f && std::fabs(later - 0.4f) < 1e-5f, "a pad: the damaged steering's pulse, 0.04 (v - 10)");
}

void testCarWear() {
    // docs/formats/car-dynamics.md, "Wear": the bases, the rates and the
    // clamp.
    assets::CarDynamics stock = makeCar(), fitted = makeCar();
    stock.contacts[3].lateralMu = 2.7f;  // the last tyre contact's, before the parts
    for (assets::DynamicsContact& c : fitted.contacts) c.lateralMu *= 1.2f;
    for (assets::DynamicsWheel& w : fitted.wheels) w.brakeMu *= 1.15f;
    const game::CarWear::Bases b = game::CarWear::bases(stock, fitted);
    check(std::fabs(b.tyreGrip - 2.7f) < 1e-6f, "the tyre base: the last tyre contact before the parts");
    check(std::fabs(b.brakes - 4600.0f) < 0.01f, "the brake base: the last wheel after the parts");

    physics::Vehicle car(fitted);
    game::CarEffects effects;
    game::CarWear wear(b, 0.5f, 0.995f);
    wear.step(car, effects, 0.0f, 1.0f, false, true);
    check(wear.tyres() == 0.5f && wear.brakes() == 0.995f, "no pedal, no wheel down: no wear");
    physics::VehicleControls brake;
    brake.brake = 1.0f;
    car.step(1.0f / 60.0f, brake, nullptr);
    wear.step(car, effects, 0.0f, 1.0f, false, false);
    check(wear.brakes() == 0.995f, "a test drive's brakes do not wear");
    wear.step(car, effects, 0.0f, 1.0f, false, true);
    check(wear.brakes() == 1.0f, "brake wear: 0.01 a second, at most 1");
}

void testTestDriveScene() {
    // docs/formats/career.md, "Test drive": the shots, the fade, the cars'
    // pedal script and SELECT.
    game::RaceCar car;
    car.dynamics = makeCar();
    {
        game::career::TestDriveScene scene({&car, &car});
        check(scene.fade() == 1.0f && scene.shot() == 0, "the scene opens black");
        scene.step(1.0f / 60.0f);
        check(scene.shot() == 1 && std::fabs(scene.eye().x + 3800.0f) < 0.01f, "the first shot at once");
        scene.step(1.0f);
        check(scene.fade() < 0.05f, "the first shot comes in from black over a second");
        check(std::fabs(scene.eye().x - (-3800.0f + 450.0f)) < 1.0f, "it moves 450 cm a second");
        const core::Vec3 start = scene.vehicle(0).centre();
        scene.step(3.5f);  // 4.5 s
        check(scene.fade() > 0.4f && scene.shot() == 1, "its last second darkens");
        check(std::fabs(scene.vehicle(0).centre().z - start.z) < 2.0f, "the cars wait on their brakes");
        scene.step(0.55f);  // 5.05 s
        check(scene.shot() == 2 && std::fabs(scene.eye().x - 600.0f) < 2.0f, "the second shot after 5 s");
        scene.step(5.0f);  // 10.05 s
        check(scene.shot() == 3, "the third after 10 s");
        scene.step(7.9f);  // 17.95 s
        check(!scene.done() && scene.engineLevel() == 0.3f, "the first car has driven off");
        check(scene.vehicle(0).centre().z - start.z > 100.0f, "it drove out ahead (+z)");
        check(scene.vehicle(1).centre().z < scene.vehicle(0).centre().z,
              "the second car, a second later, is behind it");
        scene.step(0.1f);  // 18.05 s
        check(scene.done(), "the drive after 18 s");
    }
    {
        game::career::TestDriveScene scene({&car});
        scene.step(1.0f);
        scene.select();
        scene.step(1.0f / 60.0f);
        check(scene.shot() == 2, "SELECT ends the first shot");
        scene.select();
        scene.step(1.0f / 60.0f);
        check(scene.shot() == 3, "and the second");
        check(!scene.done(), "the third runs on");
        scene.select();
        check(scene.done(), "SELECT in the third starts the drive");
    }
}

// The TV director's cut: the shot runs out, the 0.5 s transition starts on
// that frame, the next shot comes a frame later.
void testTvCut() {
    game::TvCamera tv;
    tv.start();
    game::TvCamera::Inputs in;
    const float dt = 1.0f / 60.0f;
    int frames = 0;
    float before = -1;
    while (tv.mode() == 0 && frames < 600) {
        before = tv.cutTransition();
        tv.update(in, dt);
        ++frames;
    }
    std::printf("  TV: first shot (mode %d) after %d frames\n", tv.mode(), frames);
    check(tv.mode() != 0 && before == 0.0f, "TV: the near chase's last frame starts the cut, the shot comes after");
    check(std::fabs(tv.cutTransition() - 2.0f * dt) < 1e-5f, "TV: the new shot's first frame blends 2 dt");
    for (int i = 0; i < 31; ++i) tv.update(in, dt);
    check(tv.cutTransition() < 0.0f, "TV: the transition is over in 0.5 s");
}

void testTvHold() {
    // The replay's NEXT CAR: a frame from the eye where it was, then the cut
    // transition, then a new shot.
    game::TvCamera tv;
    game::TvCamera::Inputs in;
    const float dt = 1.0f / 60.0f;
    tv.hold({100, 200, 300}, 1.0f);
    tv.update(in, dt);
    check(tv.mode() == 8 && tv.position().x == 100 && tv.cutTransition() < 0.0f, "TV: NEXT CAR holds the eye a frame");
    tv.update(in, dt);
    check(tv.mode() == 8 && tv.cutTransition() == 0.0f, "TV: then the cut transition starts");
    tv.update(in, dt);
    check(tv.mode() != 8 && tv.mode() != 0, "TV: and a new shot comes");
}

void testLoadingTips() {
    // A scripted rand(): the counters' first draws, then the type's.
    std::vector<int> draws;
    size_t next = 0;
    game::LoadingTips tips([&] { return next < draws.size() ? draws[next++] : 0; });
    draws = {18, 15};  // career 18 & 15 = 2, general 15 % 13 = 2
    check(tips.pick({"Circuit", false, false}) == 1849 + 2, "tips: a circuit takes the general tip");
    draws.push_back(1);  // (career: 3, general: 3) the career's half
    check(tips.pick({"P2P", true, false}) == 1862 + 3, "tips: a career race its own, in turn");
    draws.push_back(1);  // the team race's half
    check(tips.pick({"Circuit", true, true}) == 1822, "tips: a team race the team reminder");
    draws.insert(draws.end(), {0, 0});  // neither half: the general tip (5)
    check(tips.pick({"Circuit", true, true}) == 1849 + 5, "tips: else the general tip");
    check(tips.pick({"sprint", true, true}) == 73, "tips: a sprint's manual gears, any case");
    draws.push_back(2);
    check(tips.pick({"ShowOff", false, false}) == 1879, "tips: Show Off one of three");
}

int main() {
    testLoadingTips();
    testTvHold();
    testTvCut();
    testTestDriveScene();
    testCarWear();
    testForceFeedback();
    testCrewSpeech();
    testCrewOrders();
    testWideLens();
    // The line: a stadium of 2 x 150 m + 2 x pi x 40 m.
    const assets::RouteSpline route = makeRoute();
    const game::RouteLine line(route, "FAST");
    std::printf("  line length %.1f m\n", line.length() / 100.0f);
    check(std::fabs(line.length() / 100.0f - (300.0f + 2.0f * 3.14159f * 40.0f)) < 3.0f, "line length");
    int hint = -1;
    check(std::fabs(line.project({500, 0, 0}, hint) - 7500.0f) < 1.0f, "projects onto the first straight");

    // The game's race count (game::RaceProgress) on a loop of 36 points round
    // a 100 m circle, driven along its chords from just behind the start: s cm
    // along it, negative before point 0.
    {
        constexpr int kPoints = 36;
        std::vector<assets::SplinePoint> circle(kPoints);
        for (int i = 0; i < kPoints; ++i) {
            const float a = 2.0f * 3.14159265f * float(i) / float(kPoints);
            circle[size_t(i)].position[0] = 10000.0f * std::sin(a);
            circle[size_t(i)].position[2] = 10000.0f * std::cos(a);
        }
        const auto corner = [&](int i) {
            const auto& q = circle[size_t(((i % kPoints) + kPoints) % kPoints)].position;
            return core::Vec3{q[0], q[1], q[2]};
        };
        const core::Vec3 c01 = corner(1) - corner(0);
        const float chord = std::sqrt(core::dot(c01, c01));
        const auto at = [&](float s) -> core::Vec3 {
            const int i = int(std::floor(s / chord));
            const float f = s / chord - float(i);
            return corner(i) + (corner(i + 1) - corner(i)) * f;
        };
        const game::ProgressLine loop(circle, -1);
        const float lap = chord * float(kPoints);
        check(std::fabs(loop.lapLength() - lap) < 1.0f && std::fabs(loop.points()[2].distance - 2.0f * chord) < 0.1f,
              "progress line: lengths and distances round the loop");
        game::RaceProgress p;
        float finishedAt = -1;
        for (float s = -300; s < 2.0f * lap + 5000; s += 50) {
            if (p.update(loop, at(s), 2)) finishedAt = s;
        }
        check(finishedAt > 2.0f * lap && finishedAt < 2.0f * lap + 100 && p.lapsDone() == 2 && p.finished(),
              "two laps: finishes on the second return over the start");

        // Lap times: one second a step of 50 cm, from 300 cm behind the start.
        game::RaceProgress timed;
        for (float s = -300; s < 2.0f * lap + 5000; s += 50) {
            timed.update(loop, at(s), 3, 1.0f);
        }
        const float stepsPerLap = lap / 50.0f;
        check(timed.lapsDone() == 2 && std::fabs(timed.lastLap() - stepsPerLap) <= 1.0f &&
                  std::fabs(timed.bestLap() - stepsPerLap) <= 1.0f,
              "lap times: the second lap timed from the line, the first with its run-up");
        check(timed.lastLapBest(), "lap times: the second lap (no run-up) is a new best");
        check(std::fabs(timed.raceTime() - (2.0f * lap + 5300) / 50.0f) <= 1.0f, "the race clock runs throughout");

        // Splits: at points 0, 7, 14, 21, 28 of the 36 (n / 5 = 7), in order;
        // the second lap, quicker, shows a negative delta at its end.
        game::RaceProgress split;
        std::vector<int> passed;
        float lastDelta = 0;
        int shown = 0;
        for (float s = -300; s < 2.0f * lap + 50; s += 50) {
            split.update(loop, at(s), 3,
                         s > lap + 8.0f * chord ? 0.5f : 1.0f);  // quicker after the second lap's first split
            if (split.passedSplit() >= 0) passed.push_back(split.passedSplit());
            if (split.splitShown()) {
                ++shown;
                lastDelta = split.splitDelta();
            }
        }
        check(passed.size() == 9 && passed[0] == 0 && passed[1] == 1 && passed[4] == 4 && passed[5] == 1 &&
                  passed[8] == 4,
              "splits: 0..4 on the first lap (the line is the first), then 1..4");
        check(shown == 10 && lastDelta < 0.0f,
              "splits: shown at four splits and a timed lap, twice; the faster lap's delta negative");

        // A lap that skipped splits (turned back before them) is not timed.
        game::RaceProgress cut;
        for (float s = -300; s <= 500; s += 50) cut.update(loop, at(s), 3);   // over the line: lap 1
        for (float s = 500; s >= -1000; s -= 50) cut.update(loop, at(s), 3);  // back over it
        for (float s = -1000; s <= 500; s += 50) cut.update(loop, at(s), 3);  // and over it again
        check(cut.lapsDone() == 0 && !cut.lapTimed(), "splits: a lap without its splits is not timed");

        const game::ProgressLine sprint(circle, 20);
        game::RaceProgress q;
        finishedAt = -1;
        for (float s = -300; s < 25.0f * chord; s += 50) {
            if (q.update(sprint, at(s), 1)) finishedAt = s;
        }
        check(finishedAt > 20.0f * chord && finishedAt < 20.0f * chord + 100, "point to point: finishes past point 20");

        game::RaceProgress r;
        for (float s = -300; s <= 500; s += 50) r.update(loop, at(s), 2);
        const float ahead = r.raceDistance();
        check(r.laps() == 1 && r.next() == 1, "over the start: lap 1, heading for point 1");
        for (float s = 450; s >= -300; s -= 50) r.update(loop, at(s), 2);
        check(r.laps() == 0 && r.next() == 0 && r.raceDistance() < ahead && r.backwards() && !r.wrongWay(),
              "back over the start: the lap is taken back, going backwards (not yet the wrong way)");

        // The wrong way: facing away for over 1.5 s, cleared at once.
        game::RaceProgress w;
        for (int i = 0; i < 89; ++i) w.watchHeading(true, 1.0f / 60.0f);
        check(!w.wrongWay(), "facing away 1.48 s: not yet the wrong way");
        for (int i = 0; i < 2; ++i) w.watchHeading(true, 1.0f / 60.0f);
        check(w.wrongWay(), "facing away past 1.5 s: the wrong way");
        w.watchHeading(false, 1.0f / 60.0f);
        check(!w.wrongWay(), "facing along again: not the wrong way");
    }

    // Two AI drivers race a lap.
    const physics::CollisionMesh ground = makeGround();
    game::RaceSession race(route, &ground, 1);
    race.addCar("a", makeCar(), false);
    race.addCar("b", makeCar(), false);
    check(race.phase() == game::RaceSession::Phase::Countdown, "starts with the countdown");
    for (float t = 0; t < 5.0f; t += 0.1f) race.update(0.1f, {});
    check(race.phase() == game::RaceSession::Phase::Countdown && race.countLeft() == 1,
          "one second left: the count is 1");
    for (float t = 0; t < 1.05f; t += 0.1f) race.update(0.1f, {});
    check(race.phase() == game::RaceSession::Phase::Racing, "the race starts after 6 s");
    float t = 0;
    while (t < 120.0f && !(race.car(0).finished && race.car(1).finished)) {
        race.update(0.1f, {});
        t += 0.1f;
    }
    for (int i = 0; i < 2; ++i) {
        std::printf("  car %d: finished %d in %.1f s, top-down at (%.0f, %.0f) m\n", i, int(race.car(i).finished),
                    race.car(i).finishTime, race.car(i).vehicle->placement().m[3] / 100.0f,
                    race.car(i).vehicle->placement().m[11] / 100.0f);
    }
    check(race.car(0).finished && race.car(1).finished, "both AI drivers finish a lap");
    check(race.car(0).finishTime < 60.0f, "a lap of 550 m in under a minute");
    check(race.order().size() == 2 && race.position(race.order()[0]) == 1, "positions");
    {
        // docs/formats/car-dynamics.md, "Wear": a lap's driving wears both a
        // little, the brakes faster than the tyres.
        const game::CarWear& w = race.car(0).wear;
        std::printf("  car 0 wear: tyres %.5f, brakes %.4f\n", double(w.tyres()), double(w.brakes()));
        check(w.brakes() > 0.0f && w.brakes() < 0.5f, "a lap wears the brakes a little");
        check(w.tyres() >= 0.0f && w.tyres() < w.brakes(), "the tyres wear slower");
    }
    {
        const game::RaceSession::Car &a = race.car(0), &b = race.car(1);
        const bool firstIsA = a.finishTime < b.finishTime;
        check(a.place != b.place && (firstIsA ? a.place : b.place) == 1,
              "finishers keep their place in the finishing order");
    }

    {
        // Split screen (docs/formats/split-screen.md): two players, each
        // car driven by its own controls; the race goes on until both have
        // finished.
        game::RaceSession session(route, &ground, 1);
        session.setCareerGrid(true);  // player 1 on the first point, player 2 the second
        session.addCar("p1", makeCar(), true);
        session.addCar("p2", makeCar(), true);
        session.placeOnGrid();
        check(session.seats() == 2 && session.seatIndex(0) == 0 && session.seatIndex(1) == 1 &&
                  session.playerIndex() == 0,
              "split screen: two players, seats 0 and 1");
        physics::VehicleControls go;
        go.throttle = 1.0f;
        for (int frame = 0; frame < 600; ++frame) {  // 6 s of countdown, then 4 s: player 2 only drives
            session.setSeatControls(1, frame < 360 ? physics::VehicleControls{} : go);
            session.update(1.0f / 60.0f, physics::VehicleControls{});
        }
        const float p1 = std::fabs(session.car(0).vehicle->forwardSpeed());
        const float p2 = std::fabs(session.car(1).vehicle->forwardSpeed());
        check(p1 < 1.0f && p2 > 5.0f, "split screen: each car takes its own player's controls");
        const bool racing = session.phase() == game::RaceSession::Phase::Racing && !session.over();
        session.finishNow();
        session.update(1.0f / 60.0f, physics::VehicleControls{});
        check(racing && session.car(0).finished && session.car(1).finished &&
                  session.phase() == game::RaceSession::Phase::Finished && session.over(),
              "split screen: over once both players have finished");
    }
    {
        // A split race's recording keeps player 2's steps and plays them back
        // (and survives the file).
        game::Replay recorded;
        const auto run = [&](const game::Replay* play, game::Replay* record) {
            game::RaceSession session(route, &ground, 1);
            session.setCareerGrid(true);
            session.addCar("p1", makeCar(), true);
            session.addCar("p2", makeCar(), true);
            session.placeOnGrid();
            if (record) session.record(record);
            if (play) session.play(play);
            physics::VehicleControls go;
            go.throttle = 1.0f;
            go.steering = 0.3f;
            for (int frame = 0; frame < 600; ++frame) {
                session.setSeatControls(1, frame < 360 ? physics::VehicleControls{} : go);
                session.update(1.0f / 60.0f, physics::VehicleControls{});
            }
            return session.drawnPlacement(1);
        };
        const core::Mat4 live = run(nullptr, &recorded);
        const std::string path = "split_replay_test.jrp";
        check(recorded.save(path), "split replay saves");
        const auto loaded = game::Replay::load(path);
        std::remove(path.c_str());
        check(loaded && loaded->secondSteps.size() == recorded.steps.size() && !recorded.secondSteps.empty(),
              "split replay: player 2's steps kept, one per step");
        const core::Mat4 again = run(loaded ? &*loaded : nullptr, nullptr);
        check(live.m[3] == again.m[3] && live.m[11] == again.m[11] && std::fabs(live.m[11]) > 0.0f,
              "split replay: player 2's car where it was");
    }

    check(game::SeatWindow::seatId("SPEED1") == "SPEED2" && game::SeatWindow::seatId("NOSBG") == "NOSBG2" &&
              game::SeatWindow::seatId("CURVEWARNING") == "CURVEWARNING2" &&
              game::SeatWindow::seatId("DPADCONTROL01") == "DPADCONTROL01" &&
              game::SeatWindow::seatId("RIVAL1") == "RIVAL2" && game::SeatWindow::seatId("DIVIDER") == "DIVIDER",
          "split HUD: player 2's element ids");
    {
        // Free roam's nitrous (docs/port/free-roam.md): five seconds' rest,
        // then a tank in fifteen; no countdown.
        game::RaceSession session(route, &ground, 1);
        physics::VehicleUpgrades fitted;
        fitted.nitroAmount = 15.0f;
        session.addCar("p1", makeCar(), true, {}, game::AiDriver::kDefaultSkill, false, fitted);
        session.setNitrousRefill(5.0f, 15.0f);
        session.startCountdown(0.0f);
        check(session.phase() == game::RaceSession::Phase::Racing, "free roam: under way at once");
        physics::Vehicle& car = *session.car(0).vehicle;
        car.setNitroLeft(0.0f);
        const auto run = [&](int steps) {
            for (int i = 0; i < steps; ++i) session.update(1.0f / 60.0f, physics::VehicleControls{});
        };
        run(290);
        check(car.nitroLeft() == 0.0f, "nitrous: still empty before 5 s");
        run(460);
        check(std::fabs(car.nitroLeft() - 7.5f) < 0.2f, "half a tank 7.5 s later");
        run(600);
        check(car.nitroLeft() == 15.0f, "full, and no more");
        session.setNitrousRefill(5.0f, 0.0f);
        car.setNitroLeft(3.0f);
        run(600);
        check(car.nitroLeft() == 3.0f, "a race's nitrous does not fill again");
    }
    {
        // Split screen's HUD (docs/formats/split-screen.md, "HUD"): player
        // 2's half writes its own ids; WINNER over the half at the finish;
        // no "behind you" triangles.
        game::RaceSession session(route, &ground, 1);
        session.addCar("p1", makeCar(), true);
        session.addCar("p2", makeCar(), true);
        FakeHudWindow window;
        std::vector<std::string> strings(1500);
        game::RaceHud::Options o;
        o.splitSeat = 1;
        o.feed = false;
        game::SeatWindow half(window);
        game::RaceHud hud(half, strings, o);
        hud.open(session, session.seatIndex(1));
        check(!window.visible["WINNER2"] && !window.visible["WINNERBOX2"] && !window.text.count("RIVAL0") &&
                  !window.visible.count("RIVAL0"),
              "split HUD opens: WINNER hidden, no triangles");
        for (int frame = 0; frame < 400; ++frame) {
            session.update(1.0f / 60.0f, physics::VehicleControls{});
            hud.update(session, session.seatIndex(1), 1.0f / 60.0f);
        }
        session.finishNow();
        session.update(1.0f / 60.0f, physics::VehicleControls{});
        hud.update(session, session.seatIndex(1), 1.0f / 60.0f);
        check(window.text.count("SPEED2") && !window.text.count("SPEED1") && window.visible["WINNER2"] &&
                  window.visible["WINNERBOX2"],
              "split HUD: player 2's own readouts; WINNER once finished");
    }

    // An elimination (docs/port/elimination.md), by the lap and on a timer.
    for (const float seconds : {0.0f, 6.0f}) {
        game::RaceSession session(route, &ground, 2);
        for (const char* name : {"a", "b", "c"}) session.addCar(name, makeCar(), false);
        session.setElimination(true, seconds);
        session.placeOnGrid();
        bool lastWent = true, onTime = true, kept = true;
        std::vector<int> placeOut(3, 0);
        for (int step = 0; step < 60 * 600 && !session.over(); ++step) {
            const std::vector<int> before = session.order();
            const int outs = session.outs();
            session.update(1.0f / 60.0f, physics::VehicleControls{});
            if (session.outs() > outs) {
                const int who = session.lastOut();
                const auto& car = session.car(who);
                placeOut[size_t(who)] = car.place;
                lastWent = lastWent && car.finished && car.out && car.place == 3 - outs && session.outs() == outs + 1;
                if (seconds > 0.0f) {
                    lastWent = lastWent && before[size_t(2 - outs)] == who;
                    onTime = onTime && std::fabs(car.finishTime - seconds * float(outs + 1)) < 0.05f;
                } else {
                    for (int i = 0; i < 3; ++i)
                        onTime = onTime && (i == who || session.car(i).out || session.car(i).race.lapsDone() > outs);
                }
            }
            for (int i = 0; i < 3; ++i)
                kept = kept && (!placeOut[size_t(i)] || session.car(i).place == placeOut[size_t(i)]);
        }
        const auto& winner = session.car(session.order()[0]);
        check(
            session.over() && session.outs() == 2 && session.finishers() == 1 && winner.finished && !winner.out &&
                winner.place == 1,
            seconds > 0.0f ? "elimination on a timer: one car left, the winner" : "elimination by the lap: one winner");
        check(lastWent && onTime && kept, "elimination: the last car went out, when due, and kept its place");
        for (int step = 0; step < 240; ++step) session.update(1.0f / 60.0f, physics::VehicleControls{});
        check(session.car(session.lastOut()).vehicle->placement().m[7] < -40000.0f,
              "elimination: then gone from the track");
    }

    // Where it is offered: nowhere, but for a mod's file.
    {
        game::EliminationSettings where;
        check(!where.customRace && where.career == 0, "elimination: offered nowhere without a mod");
        game::addEliminationSettings(where, "custom_race = true\ncareer = 3\n", "a");
        game::addEliminationSettings(where, "career = 0\n", "b");
        check(where.customRace && where.career == 0, "elimination: a later file changes its own keys only");
        int refused = 0;
        for (const char* wrong : {"career = 101\n", "career = true\n", "custom_race = 1\n", "often = 1\n"}) {
            try {
                game::addEliminationSettings(where, wrong, "wrong");
            } catch (const std::exception&) {
                ++refused;
            }
        }
        check(refused == 4, "elimination: wrong settings refused");
    }

    // A championship (docs/port/championship.md): its routes, points and settings.
    {
        const std::vector<std::string> pool = {"x_r1", "x_r2", "x_p2p", "x_r3"};
        const auto routes = game::championshipRoutes("x_r2", pool, 4, 77);
        std::vector<std::string> sorted = routes, all = pool;
        std::sort(sorted.begin(), sorted.end());
        std::sort(all.begin(), all.end());
        check(routes.size() == 4 && routes[0] == "x_r2" && sorted == all &&
                  routes == game::championshipRoutes("x_r2", pool, 4, 77),
              "championship: its own route first, each once, the same each time");
        check(game::championshipRoutes("", {"x_r1", "x_r2"}, 3, 5).size() == 3 &&
                  game::championshipRoutes("", {}, 3, 5).empty(),
              "championship: routes come again when there are too few");

        const auto ways = game::championshipRoutes("", {"x_r1", "x_r1_rev", "x_r2_rev", "x_r2"}, 4, 9);
        check(ways[0].substr(0, 4) != ways[1].substr(0, 4), "championship: another road before the same one reversed");

        game::Championship c({"x_r1", "x_p2p"}, {4}, {10, 8, 6});
        game::RaceSpec spec;
        c.set(spec);
        const bool first = spec.location == "x_r1" && spec.type == "Circuit" && spec.laps == 4 && c.standings().empty();
        c.add({1, 2, 3, 4});
        c.set(spec);
        check(first && spec.location == "x_p2p" && spec.type == "P2P" && spec.laps == 1 && !c.over(),
              "championship: each race its route and laps");
        c.add({3, 1, 2, 4});
        check(c.over() && c.points(0) == 16 && c.points(1) == 18 && c.points(2) == 14 && c.points(3) == 0 &&
                  c.standings() == std::vector<int>({1, 0, 2, 3}),
              "championship: the points added up");
        {
            game::Championship each({"a_r1", "a_r2", "a_r3"}, {5, 2}, {10});
            std::string laps;
            for (; !each.over(); each.add({1})) {
                game::RaceSpec spec;
                each.set(spec);
                laps += std::to_string(spec.laps);
            }
            check(laps == "522", "championship: each race its own laps");
        }
        game::Championship level({"a", "b"}, {1}, {10, 8});
        level.add({1, 2});
        level.add({2, 1});
        check(level.standings() == std::vector<int>({1, 0}), "championship: level, the last race decides");

        game::ChampionshipSettings where;
        check(!where.customRace && where.career == 0 && !where.hosting, "championship: offered nowhere without a mod");
        game::addChampionshipSettings(where, "custom_race = true\ncareer = 4\nraces = [5]\n", "a");
        game::addChampionshipSettings(where, "points = [3, 1]\n", "b");
        check(where.customRace && where.career == 4 && where.races == std::vector<int>({5}) &&
                  where.points == std::vector<int>({3, 1}),
              "championship: a later file changes its own keys only");
        int refused = 0;
        for (const char* wrong : {"races = [1]\n", "races = 3\n", "prize = -1\n", "points = []\n", "points = [1, 2]\n",
                                  "hosting = 1\n", "x = 1\n"}) {
            try {
                game::addChampionshipSettings(where, wrong, "wrong");
            } catch (const std::exception&) {
                ++refused;
            }
        }
        check(refused == 7, "championship: wrong settings refused");
    }

    // The race HUD (game::RaceHud): its time format, and what it shows
    // through the countdown and the first seconds of a race.
    check(game::formatRaceTime(83.456f) == "01:23:45" && game::formatRaceTime(-2.0f) == "00:00:00" &&
              game::formatRaceTime(59.999f) == "00:59:98",
          "HUD times: mm:ss and hundredths x 99");
    {
        game::RaceSession session(route, &ground, 2);
        session.addCar("me", makeCar(), true);
        session.addCar("ai", makeCar(), false);
        FakeHudWindow window;
        std::vector<std::string> strings(1500);
        strings[37] = "st";
        strings[1494] = "MPH";
        game::RaceHud hud(window, strings, {});
        hud.open(session, 0);
        check(window.text["MPH1"] == "MPH" && !window.visible["COUNTDOWN1"] && !window.visible["NOSMETER1"],
              "HUD opens: units, countdown and the nitro meter (none fitted) hidden");
        physics::VehicleControls go;
        go.throttle = 1.0f;
        for (int frame = 0; frame < 600; ++frame) {  // 10 s
            session.update(1.0f / 60.0f, frame < 360 ? physics::VehicleControls{} : go);
            hud.update(session, 0, 1.0f / 60.0f);
            if (frame == 400) {  // 0.6 s into the race: the other car still behind on the grid
                const auto around = session.neighbours(0);
                std::printf("  0.6 s in: the other car %.1f m behind, %.1f m to the side\n",
                            double(-around[0].local.z / 100.0f), double(around[0].local.x / 100.0f));
                check(window.visible["RIVAL0"], "HUD: a triangle for the car behind");
            }
            if (frame == 10) {
                check(window.text["POS1"] == "-" && window.text["LAP1"] == "-" && window.text["LAPNUM1"] == "/2" &&
                          window.text["POSNUM1"] == "/2" && window.text["SPEED1"] == "000" &&
                          window.text["TIME1"] == "00:00:00",
                      "HUD on the grid: no place or lap yet, out of 2; standing still");
            }
        }
        // The leader is announced once it has held first place for 2 s.
        check(session.leadChanges() >= 1 && (session.leader() == 0 || session.leader() == 1),
              "lead tracker: a leader announced after 2 s in first place");
        check(window.textures == std::vector<std::string>{"ui_start_03", "ui_start_02", "ui_start_01", "ui_start_go"},
              "HUD countdown: 3, 2, 1, GO");
        std::printf("  after 4 s of racing: place %s%s, lap %s, speed %s, gear %s\n", window.text["POS1"].c_str(),
                    window.text["POSTH1"].c_str(), window.text["LAP1"].c_str(), window.text["SPEED1"].c_str(),
                    window.text["GEAR1"].c_str());
        check(window.text["LAP1"] == "1" && window.text["SPEED1"] != "000" && window.text["GEAR1"] != "N" &&
                  window.value["REVS1"] > 0.0f,
              "HUD racing: on lap 1, moving, in gear, revs up");
    }

    // A player's drive, recorded live and replayed in a new session: every
    // car, the AI's too, ends exactly where it did. The cars start from worn
    // tyres and brakes (a career crew's), which a replay must start from too.
    const auto drive = [&](game::Replay* record, const game::Replay* play, float startWear = 0.5f) {
        auto session = std::make_unique<game::RaceSession>(route, &ground, 1);
        session->addCar("ai", makeCar(), false);
        session->addCar("me", makeCar(), true);
        for (int i = 0; i < 2; ++i) {
            session->car(i).wear = game::CarWear(game::CarWear::bases(makeCar(), makeCar()), startWear, startWear);
        }
        if (record) session->record(record);
        if (play) session->play(play);
        for (int frame = 0; frame < 900; ++frame) {  // 15 s of uneven frames
            const float seconds = (frame % 3 == 0) ? 0.021f : 0.013f;
            physics::VehicleControls c;
            c.throttle = frame < 500 ? 0.8f : 0.2f;
            c.steering = std::sin(float(frame) * 0.05f) * 0.3f;
            c.brake = frame > 700 ? 0.6f : 0.0f;
            if (!play) {
                if (frame == 400) session->vehicle(1).setGear(3);  // a manual shift between steps
                if (frame == 600) session->requestRecover();
            }
            session->update(seconds, c);
        }
        return session;
    };
    game::Replay recorded;
    recorded.race = 42;
    const auto live = drive(&recorded, nullptr);
    check(recorded.steps.size() == live->steps() && live->steps() > 700, "every step recorded");
    const std::string path = "race_test_replay.jrp";
    check(recorded.save(path), "the replay saves");
    const auto loaded = game::Replay::load(path);
    std::remove(path.c_str());
    check(loaded && loaded->race == 42 && loaded->steps.size() == recorded.steps.size(), "and loads");
    bool sameSteps = loaded.has_value();
    for (size_t i = 0; loaded && i < recorded.steps.size(); ++i)
        sameSteps = sameSteps && loaded->steps[i] == recorded.steps[i];
    check(sameSteps, "every step comes back the same");
    const auto again = drive(nullptr, &*loaded);
    bool identical = again->steps() == live->steps();
    for (int i = 0; i < 2; ++i) {
        const core::Mat4 a = live->car(i).vehicle->placement(), b = again->car(i).vehicle->placement();
        for (int k = 0; k < 16; ++k) identical = identical && a.m[k] == b.m[k];
        identical = identical && live->car(i).progress.distance() == again->car(i).progress.distance();
    }
    std::printf("  replay: player at (%.1f, %.1f) m live, (%.1f, %.1f) m replayed\n",
                live->car(1).vehicle->placement().m[3] / 100.0f, live->car(1).vehicle->placement().m[11] / 100.0f,
                again->car(1).vehicle->placement().m[3] / 100.0f, again->car(1).vehicle->placement().m[11] / 100.0f);
    check(identical, "the replay reproduces the live run exactly, AI included");
    check(again->replayEnded() && !live->replayEnded(), "the replay knows its input ran out");
    {
        // Played from unworn cars instead, it drives another race.
        const auto unworn = drive(nullptr, &*loaded, 0.0f);
        bool same = true;
        for (int i = 0; i < 2; ++i) {
            const core::Mat4 a = live->car(i).vehicle->placement(), b = unworn->car(i).vehicle->placement();
            for (int k = 0; k < 16; ++k) same = same && a.m[k] == b.m[k];
        }
        check(!same, "a replay from other wear than the run's drives another race");
    }

    // The arcade races parser.
    const std::string text =
        "; header\n[UnlockTracks] 1\n Track a_r1\n BonusTrack b_r2\n[EndUnlock]\n"
        "[Race] 7\n Type Circuit\n Location Engstrom_r1\n NumLaps 3\n Car Player fto 3\n Car 1 celica_2 1\n"
        " Time aFTERNOON\n Weather Dry\n Challenge 1.0\n AILevel -20.0\n"
        " CarColour 0 0 138  0 4 34 0.12  0 2 16 0.08\n CarDecal 1 218 141 0\n CarWheel 16 128 128 128\n"
        " CarNeon 5 255 255\n[EndRace]\n";
    const assets::ArcadeRaces races = assets::parseArcadeRaces(text, "test");
    const assets::ArcadeRace* r = races.find(7);
    check(r && r->location == "Engstrom_r1" && r->laps == 3 && r->cars.size() == 2, "race fields");
    check(r && r->player() && r->player()->car == "fto" && r->player()->modLevel == 3, "the player's car");
    check(r && std::fabs(r->paint.base[2] - 138.0f / 255.0f) < 1e-4f &&
              std::fabs(r->paint.pearlescentShine - 0.08f) < 1e-6f,
          "paint");
    check(races.unlocks.size() == 1 && races.unlocks[0].bonusTracks[0] == "b_r2", "unlocks");

    // Crews: the drivers' names and values, the leader first.
    const std::vector<assets::Crew> crews = assets::parseCrews(
        "; CMS Crew def file\n[BeginCrew]    1\n   DriverName  \"T.K.\"   50.0  35.0   ; leader name\n"
        "   DriverName  \"Spike\"  50.0  30.0\n[EndCrew]\n[BeginCrew] 2\n   DriverName \"Biggi\" 55.0 "
        "60.0\n[EndCrew]\n");
    const assets::CrewDriver* leader = assets::crewDriver(crews, 1);
    check(
        crews.size() == 2 && leader && leader->name == "T.K." && leader->skill == 50.0f && leader->aggression == 35.0f,
        "crews: a crew's leader and values");
    check(assets::crewDriver(crews, 2) && assets::crewDriver(crews, 2)->skill == 55.0f && !assets::crewDriver(crews, 3),
          "crews: by index");

    // The engine sound (game::EngineSound) on a made-up bank of two bands:
    // idle (sounds up to 3000 rpm, recorded at 1000) and one more (from
    // 2000, recorded at 4000); the off/on gains cross over throttle 0.5-0.9.
    {
        const auto floats = [](const std::vector<float>& f) {
            std::vector<uint8_t> b(f.size() * 4);
            std::memcpy(b.data(), f.data(), b.size());
            return b;
        };
        std::vector<float> rev = {1, 3000, 1000, 2000, 9000, 4000};     // block 0
        rev.insert(rev.end(), rev.begin(), rev.begin() + 6);            // block 1 (unused by the game)
        rev.insert(rev.end(), {0, 9000, 1, 5000, 10000, 1});            // block 2
        std::vector<float> vol = {0, 1, 1, 0, 1,    1,    2500, 3000,   // idle: 1 up to 2500, out by 3000
                                  0, 1, 1, 0, 2000, 2500, 9000, 9000};  // the band: in over 2000-2500
        vol.insert(vol.end(), vol.begin(), vol.begin() + 16);
        vol.insert(vol.end(), {1, 1, 1, 0, 0, 0, 5000, 9000,            // off gain over throttle x 10000
                               0, 1, 1, 1, 5000, 9000, 10000, 10000});  // on gain
        const assets::EngineSoundTables tables = assets::parseEngineSoundTables(floats(rev), floats(vol), "test");
        check(tables.bands == 2 && tables.rev[0][1].recordedRpm == 4000.0f && tables.vol[2][1].at(7000.0f) == 0.5f,
              "engine sound tables: two bands, curves");

        game::RaceSession session(route, &ground, 1);
        session.addCar("me", makeCar(), true);
        session.addCar("ai", makeCar(), false);
        game::EngineSound mine(tables, *session.car(0).vehicle, true);
        game::EngineSound theirs(tables, *session.car(1).vehicle, false);
        physics::VehicleControls go;
        go.throttle = 1.0f;
        float lowest = 1.0f;
        for (int frame = 0; frame < 30; ++frame) {  // the grid, throttle off
            session.update(1.0f / 60.0f, {});
            mine.update(*session.car(0).vehicle, 1.0f / 60.0f, true);
            lowest = std::min(lowest, mine.soundThrottle());
        }
        const float rpm = session.car(0).vehicle->rpm();
        std::printf("  idle: %.0f rpm, pitch %d, idle volume %.2f\n", double(rpm), mine.pitch(0),
                    double(mine.idleVolume()));
        check(std::abs(mine.pitch(0) - int(rpm * 48.0f)) <= 1 && lowest >= 0.4f - 1e-6f && mine.idleVolume() > 0.0f,
              "engine sound: pitch on the recorded rpm, the blend never below 0.4");
        // Throttle on: the blend rises with a lag (4 per second), not at once.
        session.update(1.0f / 60.0f, go);
        mine.update(*session.car(0).vehicle, 1.0f / 60.0f, false);
        const float afterOne = mine.soundThrottle();
        for (int frame = 0; frame < 60; ++frame) {
            session.update(1.0f / 60.0f, go);
            mine.update(*session.car(0).vehicle, 1.0f / 60.0f, false);
            theirs.update(*session.car(1).vehicle, 1.0f / 60.0f, false);
        }
        std::printf("  throttle on: blend %.2f after a frame, %.2f after a second\n", double(afterOne),
                    double(mine.soundThrottle()));
        check(afterOne < 0.5f && mine.soundThrottle() > 0.95f, "engine sound: the blend rises with a lag");
        check(theirs.onVolume(1) == 0.0f || theirs.offVolume(1) == 0.0f,
              "engine sound: other cars switch on/off outright");

        // The other car sounds: road noise with speed, a gear clunk for the
        // player's car only, the whine once the rear wheels pass 40 rad/s.
        game::RaceSession race2(route, &ground, 1);
        race2.addCar("me", makeCar(), true);
        race2.addCar("ai", makeCar(), false);
        game::EngineSound e0(tables, *race2.car(0).vehicle, true), e1(tables, *race2.car(1).vehicle, false);
        game::CarSounds s0(*race2.car(0).vehicle, true, {}, 0.0f), s1(*race2.car(1).vehicle, false, {}, 0.0f);
        bool clunk = false, aiClunk = false;
        float road = 0, whine = 0;
        for (int frame = 0; frame < 900; ++frame) {  // the countdown, then 9 s flat out
            race2.update(1.0f / 60.0f, frame < 360 ? physics::VehicleControls{} : go);
            e0.update(*race2.car(0).vehicle, 1.0f / 60.0f, frame < 360);
            e1.update(*race2.car(1).vehicle, 1.0f / 60.0f, frame < 360);
            s0.update(*race2.car(0).vehicle, e0, 1.0f / 60.0f);
            s1.update(*race2.car(1).vehicle, e1, 1.0f / 60.0f);
            clunk = clunk || s0.gearUp;
            aiClunk = aiClunk || s1.gearUp;
            road = s0.roadVolume;
            whine = std::max(whine, s0.transmissionOn + s0.transmissionOff);
        }
        std::printf("  car sounds: road %.2f at %.0f km/h, whine up to %.3f\n", double(road),
                    double(race2.car(0).vehicle->forwardSpeed() * 3.6f), double(whine));
        check(clunk && !aiClunk && road > 0.3f && whine > 0.0f && s1.transmissionOn == 0.0f,
              "car sounds: gear clunks and whine for the player's car, road noise with speed");
    }

    // Lap records: the game's file (an 8-byte header, then 40 bytes a route:
    // the holder's name in UTF-16 in 32, the time, 4 more) and its route order.
    {
        std::vector<uint8_t> file(8 + 2 * 40, 0);
        const float none = 300.0f, set = 46.26f;
        file[8] = '-';  // UTF-16 "-"
        std::memcpy(&file[8 + 32], &none, 4);
        for (int k = 0; k < 6; ++k) file[48 + 2 * size_t(k)] = uint8_t("Player"[k]);  // UTF-16
        std::memcpy(&file[48 + 32], &set, 4);
        const std::vector<assets::LapRecord> records = assets::parseHighScores(file);
        check(records.size() == 2 && !records[0].set() && records[0].holder == "-" && records[1].set() &&
                  records[1].holder == "Player" && std::fabs(records[1].time - 46.26f) < 1e-4f,
              "lap records: holder and time per route, 300 for none");
        // A new record: the game's test, and the entry written back.
        check(assets::beatsRecord(false, 45.0f, 46.26f) && !assets::beatsRecord(false, 46.26f, 46.26f) &&
                  !assets::beatsRecord(false, 0.5f, 300.0f) && assets::beatsRecord(true, 1001.0f, 1000.0f) &&
                  !assets::beatsRecord(true, 1000.0f, 1000.0f),
              "lap records: a lap below the record (and at least 1 s), a Show Off score above it");
        std::vector<std::string> table(109);
        table[9] = "Angel_North_cruise01";
        std::vector<uint8_t> fresh = assets::emptyHighScores(table);
        check(assets::putHighScore(fresh, 1, "fthdgn", 44.5f, 16), "lap records: an entry set");
        const std::vector<assets::LapRecord> back = assets::parseHighScores(fresh);
        int32_t car = 0;
        std::memcpy(&car, fresh.data() + 8 + 40 + 0x24, 4);
        check(back.size() == 109 && back[1].holder == "fthdgn" && back[1].time == 44.5f && car == 16 &&
                  back[2].holder == "-" && back[2].time == 300.0f && back[9].time == 0.0f,
              "lap records: an empty table as the game starts one, a record written into it");
        // The route order (config/record-routes.toml): <slot> = "<world>".
        const std::vector<std::string> routes =
            assets::parseRouteList("# a comment\n1 = \"Area_R1\"\n\n3 = \"Area_R3\"   # and another\n");
        check(routes.size() == 4 && routes[0].empty() && routes[1] == "Area_R1" && routes[2].empty() &&
                  routes[3] == "Area_R3",
              "lap records: the route order's config file");
        bool threw = false;
        try {
            assets::parseRouteList("first = \"Area_R1\"\n");
        } catch (const core::ParseError&) {
            threw = true;
        }
        check(threw, "lap records: a slot that is not a number is an error");
    }

    // The bhp the menus show: the peak of curve x turbo x MaxTorque x speed
    // x 2.8 over 250 rpm steps, x 0.00048103448 - 0.5, truncated.
    {
        assets::CarDynamics engine;
        engine.torqueCurveRpm = {1000, 2000, 3000};
        engine.torqueCurveFactor = {0.5f, 1.0f, 0.5f};
        engine.maxTorque = 400;
        // The peak is at 2000 rpm: 400 x 209.44 rad/s x 2.8 = 234573 -> 112.3 -> 112.
        check(game::carBhp(engine, 1.0f) == 112, "bhp: the curve's peak");
        check(game::carBhp(engine, 1.35f) == 151, "bhp: the turbo's factor");
        engine.torqueCurveRpm = {1000, 2100};  // the last point is not sampled: 1000..2000 in steps
        engine.torqueCurveFactor = {1.0f, 1.0f};
        check(game::carBhp(engine, 1.0f) == 112, "bhp: the sweep stops below the last point");
    }

    // The garage's HUD colours: [DialColour] panel R G B, text R G B.
    {
        const std::string dials =
            ";; Dial Colours\n[DialColour] 38 39 194          182 182 253\n"
            "[DialColour]  255  255  255       0     0     0\n";
        const assets::CarDefs defs = assets::parseCarDefs(std::vector<uint8_t>(dials.begin(), dials.end()));
        check(defs.dialColours.size() == 2 && std::fabs(defs.dialColours[0].panel[2] - 194.0f / 255.0f) < 1e-5f &&
                  std::fabs(defs.dialColours[0].text[0] - 182.0f / 255.0f) < 1e-5f &&
                  defs.dialColours[1].panel[0] == 1.0f && defs.dialColours[1].text[1] == 0.0f,
              "car defs: dial colours");
    }

    // A mod's car after the game's: a new id adds, an id again replaces the
    // first in its place; BORROW lists the cars it borrows from.
    {
        const std::string text =
            "[BeginCar] A \"AY\"\nVALUE 1\n[EndCar]\n[BeginCar] B \"BEE\"\n[EndCar]\n"
            "[BeginCar] a \"MOD AY\"\nVALUE 2\nBORROW monaro\n[EndCar]\n"
            "[BeginCar] commodore \"COMMODORE\"\nBORROW monaro\n[EndCar]\n";
        const assets::CarDefs defs = assets::parseCarDefs(std::vector<uint8_t>(text.begin(), text.end()));
        check(defs.cars.size() == 3 && defs.cars[0].displayName == "MOD AY" && defs.cars[0].value == 2 &&
                  defs.cars[1].id == "B" && defs.cars[2].id == "commodore",
              "car defs: an id again replaces the first in its place");
        check(defs.cars[2].borrow.size() == 1 && defs.cars[2].borrow[0] == "monaro" && defs.cars[1].borrow.empty(),
              "car defs: BORROW");
    }

    // The track intro (.cam): one shot of two keys, a 0.5 s delay, 2 s
    // from key 0 to key 1, then 1 s on key 1; a second shot of one key.
    {
        std::vector<uint8_t> cam;
        const auto u32 = [&](uint32_t v) {
            for (int i = 0; i < 4; ++i) cam.push_back(uint8_t(v >> (8 * i)));
        };
        const auto f32 = [&](float f) {
            uint32_t v;
            std::memcpy(&v, &f, 4);
            u32(v);
        };
        const auto key = [&](float time, float fov, float x) {
            f32(time);
            f32(fov);
            u32(0xcccccccc);
            f32(x), f32(100), f32(0);
            f32(1), f32(0), f32(0), f32(0);  // w, x, y, z: looking along +z
            u32(0xcccccccc);
            f32(0), f32(0), u32(0);
        };
        u32(2);
        f32(0.5f), u32(2), key(2.0f, 1.0f, 0.0f), key(1.0f, 0.5f, 1000.0f);
        f32(0.0f), u32(1), key(0.5f, 1.0f, 5000.0f);
        const assets::IntroCamera parsed = assets::parseIntroCamera(cam, "test.cam");
        check(parsed.shots.size() == 2 && parsed.shots[0].keys.size() == 2 && parsed.shots[0].delay == 0.5f &&
                  parsed.shots[0].keys[1].position[0] == 1000.0f,
              "intro: .cam read");
        game::TrackIntro intro(parsed);
        const float dt = 1.0f / 60.0f;
        float elapsed = 0;
        bool midway = false, cut = false;
        while (intro.update(dt) && elapsed < 60.0f) {
            elapsed += dt;
            if (std::fabs(elapsed - 1.5f) < dt / 2) {
                // The 0.5 s delay, then half the move: the doubled end keys
                // make the curve's middle the keys' middle.
                midway = std::fabs(intro.position().x - 500.0f) < 30.0f && std::fabs(intro.fovScale() - 0.75f) < 0.02f;
            }
            if (intro.cutTransition() == 0.0f) cut = true;  // the cut's frame
        }
        std::printf("  intro ran %.2f s\n", elapsed);
        check(midway, "intro: half way between the keys after the delay and half the move");
        check(cut, "intro: a transition at the cut");
        check(std::fabs(elapsed - 4.0f) < 0.1f, "intro: lasts the delay, the move, the hold and the second shot");
        check(intro.done(), "intro: done");
    }

    // The driving aids' bends on the oval: two 180-degree right turns of
    // 125 m (over 2.25 rad: type 3, red), and the warning 2.5 s ahead.
    {
        const game::ProgressLine fast(route.splines.at("FAST"), -1);
        const std::vector<game::Bend> bends = game::findBends(fast);
        check(bends.size() == 2 && bends[0].type == 3 && bends[1].type == 3 && bends[0].start < bends[0].mid,
              "aids: the oval's two bends, red right turns");
        if (!bends.empty()) {
            const game::Bend& b = bends[0];
            game::CornerWarning near, far;
            near.update(bends, fast, b.start - 2, b.distance - 4000.0f, 20.0f);  // 2 s away at 20 m/s
            far.update(bends, fast, b.start - 2, b.distance - 6000.0f, 20.0f);   // 3 s away
            game::CornerWarning inside;
            inside.update(bends, fast, b.start + 1, b.distance + 500.0f, 20.0f);
            check(near.type() == 3 && far.type() == 0 && inside.type() == 3,
                  "aids: the arrow from 2.5 s before the bend to its middle");
        }
    }

    // Off-road drag: the same car coasting on flat tarmac and on flat sand
    // (game::OffroadDrag): the sand slows it much more.
    {
        const auto coast = [&](int surfaceType) {
            assets::TrackCollision c;
            c.surfaces.resize(1);
            c.surfaces[0].type = uint32_t(surfaceType);
            c.vertices = {{-200000, 0, -200000}, {200000, 0, -200000}, {200000, 0, 200000}, {-200000, 0, 200000}};
            assets::CollisionTriangle a, b;
            a.vertices = {0, 2, 1};
            b.vertices = {0, 3, 2};
            a.normal = b.normal = {0, 1, 0};
            c.triangles = {a, b};
            const physics::CollisionMesh flat(c, 20000.0f);
            physics::Vehicle car(makeCar());
            car.place({0, 2, 0}, 0.0f);
            car.setGear(2);  // first
            game::OffroadDrag drag;
            physics::VehicleControls go;
            go.throttle = 1.0f;
            const float dt = 1.0f / 60.0f;
            for (int i = 0; i < 240; ++i) car.step(dt, go, &flat, {});  // up to speed on any ground
            const float before = car.forwardSpeed();
            physics::VehicleControls coastControls;
            for (int i = 0; i < 120; ++i) {
                drag.apply(car, dt, false);
                car.step(dt, coastControls, &flat, {});
            }
            std::printf("  surface %d: %.1f -> %.1f m/s, drag factor %.1f\n", surfaceType, before, car.forwardSpeed(),
                        drag.level());
            return before - car.forwardSpeed();
        };
        const float tarmac = coast(0), sand = coast(1);
        check(sand > tarmac + 3.0f, "off-road: sand slows a coasting car much more than tarmac");
    }

    // FogColour sets both fog colours, as the game reads it; a later line wins.
    {
        const assets::AtmosphereFile atm("FogColour 228 228 238\nFogColourBack 0 0 255\n");
        float front[3], back[3];
        atm.colour("FogColourFront", front);
        atm.colour("FogColourBack", back);
        check(std::fabs(front[0] - 228.0f / 255.0f) < 1e-4f && back[0] == 0.0f && back[2] == 1.0f,
              "atmosphere: FogColour sets both fog colours, a later FogColourBack wins");
    }

    // The weather of a wet race (game::Weather).
    {
        game::Weather always;
        for (int i = 0; i < 600; ++i) always.update(0.1f);
        check(always.raining() && always.rain() == 1.0f && always.wetness() == 1.0f,
              "weather: without the keys it rains throughout on a wet road");

        const assets::AtmosphereFile atm(
            "[BeginAtmosphere]\nWet\nMinRoadWetness 0.0\nMaxRoadWetness 1.0\nRoadWetnessTime 60\n"
            "MinRainOnTime 5\nMaxRainOnTime 10\nMinRainOffTime 5\nMaxRainOffTime 10\n[EndAtmosphere]\n");
        game::Weather w(&atm, 7);
        float clock = 0, lastWetness = 0;
        bool firstBurstEnds = false, wetterOnly = true, intensityOk = true;
        while (clock < 120.0f) {
            w.update(0.1f);
            clock += 0.1f;
            if (std::fabs(clock - 9.95f) < 0.06f && !w.raining()) firstBurstEnds = false;
            if (std::fabs(clock - 10.05f) < 0.06f) firstBurstEnds = !w.raining();
            if (w.wetness() < lastWetness) wetterOnly = false;
            if (w.rain() < 0.0f || w.rain() > 1.0f) intensityOk = false;
            lastWetness = w.wetness();
        }
        check(firstBurstEnds, "weather: the first burst lasts MaxRainOnTime");
        check(wetterOnly && intensityOk && lastWetness > 0.3f && lastWetness <= 1.0f,
              "weather: the road gets wetter while it rains, never drier");
    }

    // Performance parts: a catalogue, the arcade choice, and what they do.
    {
        assets::PartCatalogue catalogue;
        const std::string turbos =
            "[BeginMod] TURBO\n LEVEL Street\n PHYSICS 0.25 0 0 0\n DATAVAL 1.25\n[EndMod]\n"
            "[BeginMod] TURBO\n LEVEL Competition\n DATAVAL 1.35\n[EndMod]\n"
            "[BeginMod] TURBO\n LEVEL Prototype\n DATAVAL 1.4\n[EndMod]\n";
        const std::string others =
            "[BeginMod] NITRO\n LEVEL COMPETITION\n DATAVAL 1.45\n[EndMod]\n"
            "[BeginMod] EXHAUST\n LEVEL Competition\n DATAVAL 1.2\n[EndMod]\n"
            "[BeginMod] INDUCTION\n LEVEL COMPETITION\n DATAVAL 1.1\n[EndMod]\n"
            "[BeginMod] BRAKE\n LEVEL Competition\n DATAVAL 1.5\n[EndMod]\n"
            "[BeginMod] TYRE\n LEVEL Competition\n DATAVAL 1.2\n[EndMod]\n"
            "[BeginMod] SUSPENSION\n LEVEL COMPETITION\n DATAVAL 2.0\n[EndMod]\n";
        assets::addParts(catalogue, turbos, "turbos.txt");
        assets::addParts(catalogue, others, "others.txt");
        check(catalogue.of(assets::PartCategory::Turbo).size() == 3 &&
                  catalogue.of(assets::PartCategory::Turbo)[0].level == 0 &&
                  catalogue.of(assets::PartCategory::Turbo)[2].level == 3 &&
                  std::fabs(catalogue.of(assets::PartCategory::Turbo)[0].rating[0] - 0.25f) < 1e-6f,
              "parts: read");
        {
            assets::PartCatalogue modded = catalogue;
            assets::addParts(modded, "[BeginMod] TURBO\n LEVEL Prototype\n DATAVAL 1.6\n[EndMod]\n", "x.txt", "mymod");
            const auto& turbos2 = modded.of(assets::PartCategory::Turbo);
            check(turbos2.size() == 4 && turbos2[0].source == "base" && turbos2[3].source == "mymod" &&
                      turbos2[3].value == 1.6f,
                  "parts: a mod's added after the game's, keeping their numbers");
        }

        std::minstd_rand random(7);
        int horn = 1;
        const game::FittedParts level2 = game::arcadeParts(catalogue, 2, random, horn);
        const game::FittedParts best = game::arcadeParts(catalogue, 4, random, horn);
        const game::FittedParts stock = game::arcadeParts(catalogue, 0, random, horn);
        check(level2[assets::PartCategory::Turbo] == 1 && best[assets::PartCategory::Turbo] == 2 &&
                  stock[assets::PartCategory::Turbo] == -1 && level2.horn == 1 && best.horn == 2 &&
                  level2.nitroTank == 15.0f && stock.nitroTank == 0.0f,
              "parts: arcade mod levels (2: Competition, 4: the best, 0: stock), horns in turn");

        {
            // A crew's races: a driver's car the same whatever the race and grid.
            assets::PartCatalogue many = catalogue;
            for (int i = 0; i < 8; ++i)
                assets::addParts(many, "[BeginMod] TURBO\n LEVEL COMPETITION\n DATAVAL 1.5\n[EndMod]\n", "x.txt");
            const auto spike = [&](int number, bool crewed, int others) {
                game::RaceSpec race;
                race.number = number;
                race.crewLooks = crewed;
                for (int i = 0; i <= others; ++i) {
                    game::RaceSpecCar c;
                    c.car = "clio";
                    c.modLevel = 2;
                    c.driver = 1;
                    c.member = others - i;
                    race.cars.push_back(c);
                }
                const game::FittedParts parts = game::arcadeEntries(race, {}, &many).back().parts;
                return std::make_pair(parts[assets::PartCategory::Turbo], parts.horn);
            };
            bool same = true, varies = false;
            for (int n = 1; n < 20; ++n) {
                same = same && spike(n, true, n % 3) == spike(1, true, 0);
                varies = varies || spike(n, false, 0) != spike(1, false, 0);
            }
            check(same && varies, "a crew's car keeps its parts from race to race, an arcade race's does not");
        }

        assets::CarDynamics car = makeCar();
        const assets::CarDynamics before = car;
        physics::VehicleUpgrades up;
        game::applyParts(level2, catalogue, false, car, up);
        const assets::DynamicsContact* tyre = nullptr;
        const assets::DynamicsContact* tyreBefore = nullptr;
        for (size_t i = 0; i < car.contacts.size(); ++i) {
            if (car.contacts[i].kind == assets::DynamicsContact::Kind::Tyre) {
                tyre = &car.contacts[i];
                tyreBefore = &before.contacts[i];
                break;
            }
        }
        check(
            std::fabs(up.turbo - 1.35f) < 1e-6f && std::fabs(up.nitroTorque - 1.65f) < 1e-6f && up.nitroAmount == 15.0f,
            "parts: turbo is the part's value, nitro its value + 0.2, a full tank");
        check(std::fabs(car.maxTorque - before.maxTorque * 1.2f * 1.1f) < 1e-3f &&
                  std::fabs(car.wheels[0].brakeMu - before.wheels[0].brakeMu * 1.5f) < 1e-4f && tyre &&
                  std::fabs(tyre->stiffness - tyreBefore->stiffness * 2.0f) < 1e-2f &&
                  std::fabs(tyre->lateralMu - tyreBefore->lateralMu * 1.2f) < 1e-5f &&
                  tyre->longitudinalMu == tyreBefore->longitudinalMu,
              "parts: torque x exhaust x induction, brakes, springs and lateral grip");
        physics::VehicleUpgrades stockUp;
        assets::CarDynamics stockCar = makeCar();
        game::applyParts(stock, catalogue, true, stockCar, stockUp);
        check(std::fabs(stockUp.turbo - 1.01f) < 1e-6f && stockUp.nitroAmount == 0.0f &&
                  stockCar.maxTorque == before.maxTorque,
              "parts: a stock STOCKTURBO car: turbo 1.01, no nitro, its own torque");
    }

    // Tunnels and reverb zones (game::TrackZones): Downtown's tunnel01 box,
    // placed turned a quarter about y and lifted; a reverb sphere.
    {
        assets::DlhMarker box;
        box.kind = assets::DlhMarker::Box;
        const float lo[3] = {-2634.5f, 0.0f, -13778.3f}, hi[3] = {2634.5f, 4554.0f, 13778.3f};
        std::memcpy(box.min, lo, sizeof lo);
        std::memcpy(box.max, hi, sizeof hi);
        core::Mat4 place = core::Mat4::rotationY(1.5707963f);
        place.m[3] = 24895.2f, place.m[7] = -2855.2f, place.m[11] = -28092.2f;
        assets::DlhMarker ball;
        ball.kind = assets::DlhMarker::Sphere;
        ball.centre[0] = 100.0f;
        ball.radius = 500.0f;
        game::TrackZones zones;
        zones.add("TUNNEL01", box, place);
        zones.add("reverb01", ball, core::Mat4::translation({0, 0, 50000}));
        zones.add("crowd01", box, core::Mat4::identity());
        check(zones.size() == 2, "zones: tunnel* and reverb* markers only, any case");
        using Kind = game::TrackZones::Kind;
        // Turned a quarter, the box's long side (local z) runs along world x.
        check(zones.inside(Kind::Tunnel, {24895.2f + 13000.0f, -2855.2f + 100.0f, -28092.2f + 2000.0f}),
              "zones: inside a turned tunnel box, along its length");
        check(!zones.inside(Kind::Tunnel, {24895.2f + 2000.0f, -2855.2f + 100.0f, -28092.2f + 13000.0f}),
              "zones: outside it across its width");
        check(!zones.inside(Kind::Tunnel, {24895.2f, -2855.2f - 1.0f, -28092.2f}), "zones: below its floor");
        check(zones.inside(Kind::Reverb, {550.0f, 0, 50000}) && !zones.inside(Kind::Reverb, {650.0f, 0, 50000}),
              "zones: a reverb sphere round its placed centre");
        check(!zones.inside(Kind::Tunnel, {100.0f, 0, 50000}), "zones: kinds kept apart");
    }

    // The chase camera under nitro (game::ChaseCamera): the zoom, the shake
    // and the blur amounts.
    {
        game::ChaseCamera cam;
        game::ChaseCamera::Inputs in;
        in.forwardSpeed = 58.0f;  // 210 km/h
        const core::Mat4 car = core::Mat4::identity();
        for (int i = 0; i < 600; ++i) cam.update(car, 58.0f, 1.0f / 60.0f, in, nullptr);
        const float cruise = cam.lensScale();
        check(std::fabs(cruise - 1.5f) < 0.01f && cam.blurCentre() == 0.0f && cam.blurEdge() > 0.7f,
              "camera at 210 km/h: zoom 1.5, the edges blurred, the centre not");
        in.nitro = true;
        float pitchMin = 1.0f, pitchMax = -1.0f;
        for (int i = 0; i < 600; ++i) {
            cam.update(car, 58.0f, 1.0f / 60.0f, in, nullptr);
            const core::Mat4 v = cam.viewMatrix();
            const float look = v.m[9];  // the view's forward y: the pitch's sine (in the view's z row)
            pitchMin = std::min(pitchMin, look);
            pitchMax = std::max(pitchMax, look);
        }
        std::printf("  nitro: zoom %.3f, blur %.2f / %.2f, pitch swing %.4f\n", double(cam.lensScale()),
                    double(cam.blurEdge()), double(cam.blurCentre()), double(pitchMax - pitchMin));
        check(std::fabs(cam.lensScale() - 1.8f) < 0.01f && cam.blurCentre() > 0.45f,
              "camera with nitro: zoom 1.8, the centre blurred too");
        check(pitchMax - pitchMin > 0.005f && pitchMax - pitchMin < 0.15f, "camera with nitro: it shakes, a little");
        game::ChaseCamera wide;
        wide.setWidescreen(true);
        for (int i = 0; i < 600; ++i) wide.update(car, 58.0f, 1.0f / 60.0f, in, nullptr);
        check(wide.lensScale() > 1.2f && wide.lensScale() < 1.45f, "camera with nitro, widescreen: a smaller zoom");
    }

    // The damage (game::CarDamage): a box of a car, 4.4 m long, a bumper at
    // each end and a bonnet; knocks on the front bumper's middle.
    {
        game::DamageShape shape;
        shape.front = shape.rear = shape.bonnet = true;
        const auto grid = [](int part, float x0, float x1, float y0, float y1, float z0, float z1) {
            game::DamageShape::Mesh m;
            m.part = part;
            for (int a = 0; a <= 10; ++a) {
                for (int b = 0; b <= 10; ++b) {
                    for (int c = 0; c <= 4; ++c) {
                        m.points.push_back({x0 + (x1 - x0) * float(a) / 10.0f, y0 + (y1 - y0) * float(b) / 10.0f,
                                            z0 + (z1 - z0) * float(c) / 4.0f});
                    }
                }
            }
            return m;
        };
        shape.meshes.push_back(grid(game::DamageShape::Other, -85, 85, -30, 100, -220, 220));
        shape.meshes.push_back(grid(game::DamageShape::FrontBumper, -85, 85, -20, 40, 195, 220));
        shape.meshes.push_back(grid(game::DamageShape::RearBumper, -85, 85, -20, 40, -220, -195));
        shape.meshes.push_back(grid(game::DamageShape::Bonnet, -70, 70, 40, 60, 60, 190));
        const auto knocks = [&](game::CarDamage& d, float impulse, int count) {
            game::CarDamage::Knock k;
            k.impulse = impulse;
            k.point = {0, 10, 210};
            k.normal = {0, 0, -1};
            for (int i = 0; i < count; ++i) d.knock(k, false, nullptr);
        };
        const auto front = [](const game::CarDamage& d) { return d.part(game::DamageShape::FrontBumper); };

        game::CarDamage light;
        light.setShape(shape);
        knocks(light, 400.0f, 20);
        check(front(light) == 0.0f, "damage: knocks of 400 or less dent nothing");

        game::CarDamage big;
        big.setShape(shape);
        knocks(big, 40000.0f, 1);
        std::printf("  damage: one knock of 40000: F %.2f\n", double(front(big)));
        check(front(big) > 0.05f && front(big) < 0.99f, "damage: one big knock does not crush the bumper");

        game::CarDamage medium;
        medium.setShape(shape);
        float steering = 0, nitro = 15, turbo = 1.3f;
        int hits = 0;
        while (!medium.nitroLeaking() && hits < 100) {
            knocks(medium, 2000.0f, 1);
            ++hits;
            medium.update(steering, nitro, turbo, true, true, true);
        }
        std::printf("  damage: %d knocks of 2000 to F %.2f, R %.2f, B %.2f\n", hits, double(front(medium)),
                    double(medium.part(game::DamageShape::RearBumper)), double(medium.part(game::DamageShape::Bonnet)));
        check(medium.nitroLeaking() && hits > 3 && hits < 60, "damage: a run of knocks on the front starts the leak");
        check(medium.headlightsBroken(), "damage: ... and the headlights are broken by then");
        check(!medium.steeringDamaged() && !medium.turboBlown(),
              "damage: the front alone bends no steering, blows no turbo");
        medium.update(steering, nitro, turbo, true, true, true);
        check(std::fabs(nitro - 15.0f * 0.995f) < 1e-3f, "damage: the tank leaks 0.5 % a frame");
        float aiNitro = 15;
        medium.update(steering, aiNitro, turbo, true, true, false);
        check(aiNitro == 15.0f, "damage: ... the local player's only");
    }

    {
        // NITRO: only past 0.9 throttle, off the brake, with a nitro fitted;
        // an Extreme Nitrous race keeps the tank full and fires it without
        // NITRO.
        physics::VehicleUpgrades fitted;
        fitted.nitroAmount = 15.0f;
        const auto fires = [&](bool extreme, float throttle, bool nitro, float brake) {
            game::RaceSession session(route, &ground, 1, 0.0f);
            session.addCar("me", makeCar(), true, {}, game::AiDriver::kDefaultSkill, false, fitted);
            session.setExtremeNitro(extreme);
            physics::VehicleControls c;
            c.throttle = throttle;
            c.brake = brake;
            c.nitro = nitro;
            session.car(0).vehicle->setGear(2);  // (PlayerInput takes first gear from the pedal)
            for (int frame = 0; frame < 30; ++frame) session.update(1.0f / 60.0f, c);
            const physics::Vehicle& v = *session.car(0).vehicle;
            return v.nitroOn() && (!extreme || v.nitroLeft() > 14.9f);  // refilled before each step
        };
        check(fires(false, 1.0f, true, 0.0f) && !fires(false, 0.8f, true, 0.0f) && !fires(false, 1.0f, true, 0.2f) &&
                  !fires(false, 1.0f, false, 0.0f) && fires(true, 1.0f, false, 0.0f),
              "NITRO: past 0.9 throttle and off the brake; Extreme Nitrous fires it, the tank kept full");
    }

    {
        // AUTO-GEARS: the player's gearbox follows the option every step; a
        // Sprint is manual whatever it says; with it on the gear buttons do
        // nothing.
        const auto gearbox = [&](bool autoGears, bool sprint) {
            game::RaceSession session(route, &ground, 1);
            session.addCar("me", makeCar(), true);
            session.setAutoGears(autoGears);
            session.setSprint(sprint);
            for (int frame = 0; frame < 30; ++frame) session.update(1.0f / 60.0f, physics::VehicleControls{});
            return session.car(0).vehicle->automatic;
        };
        check(gearbox(true, false) && !gearbox(false, false) && !gearbox(true, true),
              "AUTO-GEARS: automatic as the option says, manual in a Sprint");
        game::PlayerInput input(1.0f);
        physics::Vehicle car(makeCar());
        game::PlayerInput::Raw shift;
        shift.gearUp = true;
        car.setGear(3);
        car.automatic = true;
        input.update(shift, car, 1.0f / 60.0f);
        const int automaticGear = car.gear();
        car.automatic = false;
        input.update(shift, car, 1.0f / 60.0f);
        check(automaticGear == 3 && car.gear() == 4, "AUTO-GEARS: the gear buttons shift only with it off");
    }

    {
        // HOLD BRAKE TO REVERSE: off, BRAKE only brakes; on, held at a
        // standstill it engages reverse and then drives; THROTTLE goes
        // forward again.
        physics::Vehicle car(makeCar());
        car.setGear(2);
        game::PlayerInput::Raw brake;
        brake.brake = 1.0f;
        game::PlayerInput off(1.0f), on(1.0f);
        on.setBrakeReverses(true);
        physics::VehicleControls c;
        for (int i = 0; i < 30; ++i) c = off.update(brake, car, 1.0f / 60.0f);
        const bool offKept = car.gear() == 2 && c.brake > 0.0f && c.throttle == 0.0f;
        for (int i = 0; i < 10; ++i) c = on.update(brake, car, 1.0f / 60.0f);
        const bool notYet = car.gear() == 2;  // a short press only brakes
        for (int i = 0; i < 10; ++i) c = on.update(brake, car, 1.0f / 60.0f);
        const bool reversing = car.gear() == 0 && c.brake == 0.0f && c.throttle > 0.9f;
        // Let go in reverse, then BRAKE again: it drives backwards again.
        c = on.update(game::PlayerInput::Raw{}, car, 1.0f / 60.0f);
        const bool released = car.gear() == 0 && c.throttle == 0.0f;
        c = on.update(brake, car, 1.0f / 60.0f);
        const bool again = car.gear() == 0 && c.brake == 0.0f && c.throttle > 0.9f;
        game::PlayerInput::Raw go;
        go.throttle = 1.0f;
        on.update(go, car, 1.0f / 60.0f);
        check(offKept && notYet && reversing && released && again && car.gear() == 2,
              "HOLD BRAKE TO REVERSE: held at a standstill, BRAKE reverses (again after a let go); THROTTLE goes "
              "forward");
    }

    {
        // The STEERING WHEEL page and the setup's MULTI-TURN WHEEL: a pad
        // through (1.1 - 1.1 s) + 0.07, always shrunk with speed; a wheel at
        // once through (1.65 - 1.65 s) + 0.8; a multi-turn wheel linear x
        // (sensitivity + 1).
        physics::Vehicle car(makeCar());
        game::PlayerInput::Raw half;
        half.steering = 0.5f;
        game::PlayerInput multi(1.0f), wheel(1.0f), pad(1.0f), padFlat(1.0f);
        multi.setWheel(true, true, true);
        wheel.setWheel(true, true);
        padFlat.setWheel(false, false);
        const float m = multi.update(half, car, 1.0f / 60.0f).steering;
        const float w = wheel.update(half, car, 1.0f / 60.0f).steering;
        float p = 0, f = 0;
        for (int i = 0; i < 300; ++i) {  // standing still: the shrink is 1 either way
            p = pad.update(half, car, 1.0f / 60.0f).steering;
            f = padFlat.update(half, car, 1.0f / 60.0f).steering;
        }
        check(std::fabs(m - std::min(1.0f, 0.83f * 0.75f)) < 1e-5f &&
                  std::fabs(w - 0.83f * std::pow(0.5f, 1.625f)) < 1e-4f && std::fabs(p - f) < 1e-5f &&
                  std::fabs(p - 0.83f * std::pow(0.5f, 0.62f)) < 1e-4f,
              "steering: a multi-turn wheel linear, a wheel at once through its curve, a pad through its own");
        // The stick thrown the other way: the turn drops to straight at once.
        game::PlayerInput flick(1.0f);
        game::PlayerInput::Raw left, right;
        left.steering = -1.0f;
        right.steering = 1.0f;
        for (int i = 0; i < 120; ++i) flick.update(left, car, 1.0f / 60.0f);
        const float turned = flick.update(right, car, 1.0f / 60.0f).steering;
        check(turned >= 0.0f && turned < 0.04f, "steering: across the centre it drops to straight first");
    }

    {
        // The pedals count past 0.2; the automatic gearbox: REVERSE takes
        // reverse at any speed, THROTTLE first gear, or neutral when standing
        // on the brake.
        physics::Vehicle car(makeCar());
        game::PlayerInput input(1.0f);
        game::PlayerInput::Raw light;
        light.throttle = 0.15f;
        light.brake = 0.15f;
        light.handbrake = 0.25f;
        car.setGear(2);
        const physics::VehicleControls c = input.update(light, car, 1.0f / 60.0f);
        const bool deadZones = c.throttle == 0.0f && c.brake == 0.0f && c.handbrake == 1.0f;
        game::PlayerInput::Raw rev;
        rev.reverse = 1.0f;
        input.update(rev, car, 1.0f / 60.0f);
        const bool reversed = car.gear() == 0;
        game::PlayerInput::Raw launch;
        launch.throttle = 1.0f;
        launch.brake = 1.0f;
        input.update(launch, car, 1.0f / 60.0f);
        const bool neutral = car.gear() == 1;
        game::PlayerInput::Raw go;
        go.throttle = 1.0f;
        input.update(go, car, 1.0f / 60.0f);
        check(deadZones && reversed && neutral && car.gear() == 2,
              "pedals past 0.2; automatic: REVERSE, neutral on the brake, then first gear");
    }

    {
        // HOLD BRAKE TO REVERSE with the gas: the gas and the brake together
        // never start the hold (automatic: neutral stays neutral), and with
        // manual gears THROTTLE leaves reverse.
        physics::Vehicle car(makeCar());
        game::PlayerInput input(1.0f);
        input.setBrakeReverses(true);
        game::PlayerInput::Raw both;
        both.throttle = 1.0f;
        both.brake = 1.0f;
        for (int i = 0; i < 60; ++i) input.update(both, car, 1.0f / 60.0f);
        const bool stayedNeutral = car.gear() == 1;
        car.automatic = false;
        car.setGear(0);
        game::PlayerInput::Raw go;
        go.throttle = 1.0f;
        input.update(go, car, 1.0f / 60.0f);
        check(stayedNeutral && car.gear() == 2,
              "HOLD BRAKE TO REVERSE: not with the gas held; manual: THROTTLE leaves reverse");
    }

    {
        // Driver modes: a crew's driver alone eases off; in a fight it
        // attacks and its meter fills, faster with a car close ahead; out of
        // it, past a meter of 0.5, it settles to steady.
        game::Dice dice(3);
        game::DriverMode alone, fight;
        alone.start(true, dice);
        fight.start(true, dice);
        game::DriverMode::Input in;
        in.named = true;
        in.aggression = 60;
        in.place = 2;
        for (int i = 0; i < 6 * 60; ++i) alone.update(in, 1.0f / 60.0f);
        in.gapAhead = 10;
        for (int i = 0; i < 6 * 60; ++i) fight.update(in, 1.0f / 60.0f);
        // 6 s attacking at f = 2 - 0.04 x 10 = 1.6: 1.6 x 1.4 / 60 x 6.
        check(alone.mode() == 0 && fight.mode() == 2 && std::fabs(fight.meter() - 0.224f) < 0.01f,
              "driver modes: alone eases off; a fight attacks, the meter filling");
        in.gapAhead = 200;
        in.gapBehind = 95;
        for (int i = 0; i < 60 * 60; ++i) fight.update(in, 1.0f / 60.0f);
        check(fight.mode() == 1 || fight.mode() == 2, "driver modes: out of a fight it settles about 0.5");
        check(std::fabs(fight.mistakeInterval() - ((2.0f - fight.meter()) * (fight.mode() == 1 ? 100.0f : 20.0f) +
                                                   (fight.mode() == 1 ? 12.0f : 0.5f))) < 1e-4f,
              "driver modes: the mistakes' interval by mode and meter");
    }

    {
        // The grid: blips on and off; over the last 8 s the on blips come
        // to full throttle.
        game::Dice dice(5);
        game::GridRevs revs;
        revs.start(dice);
        int switches = 0;
        float last = -1.0f, early = 0.0f, late = 0.0f;
        for (int i = 0; i < 12 * 60; ++i) {
            const float countdown = 12.0f - float(i) / 60.0f;
            const float t = revs.update(countdown, 1.0f / 60.0f, dice);
            if (last >= 0.0f && t != last) ++switches;
            last = t;
            (countdown > 8.0f ? early : late) = std::max(countdown > 8.0f ? early : late, t);
        }
        check(switches > 10 && early < 0.96f && late == 1.0f, "grid revs: blips on and off, full on by the go");
    }

    {
        // The HARD difficulty: base skill 0.75 x + 0.25, before the rubber band.
        game::Pace normal, hard;
        game::Dice dice(1);
        game::Pace::Input in;
        in.baseSkill = 0.6f;
        in.named = true;
        in.playerPlace = 1;
        in.place = 1;  // ahead (no gap sampled): no rubber band
        float throttle = 1;
        normal.update(in, dice, 0.0f, throttle);
        in.hard = true;
        hard.update(in, dice, 0.0f, throttle);
        check(std::fabs(normal.skill() - 0.6f) < 1e-6f && std::fabs(hard.skill() - 0.7f) < 1e-6f,
              "AI: HARD raises the base skill to 0.75 x + 0.25");
    }

    {
        // The camera button's views, a mod's added (docs/port/camera-views.md).
        const auto cycle = [](const game::RaceViews& views) {
            game::ChaseCamera cam;
            cam.setViews(views);
            std::string ids;
            for (size_t i = 0; i <= views.cycle.size(); ++i, cam.nextView()) ids += cam.view().id + " ";
            return ids;
        };
        game::RaceViews views = game::RaceViews::standard();
        check(cycle(views) == "near far in-car near " && views.withFieldOfView(1.3f) == 1.3f,
              "cameras: the game's three views and lens");
        game::addRaceViews(views, "[view.bumper]\non-car = true\nplace = [0, 40, 130]\nshows-car = false\n", "a");
        game::addRaceViews(views, "field-of-view = 1.2\n[view.farthest]\nafter = \"far\"\nplace = [0, 270, -830]\n",
                           "b");
        check(cycle(views) == "near far farthest in-car bumper near ", "cameras: a mod's views where it puts them");
        check(std::fabs(views.withFieldOfView(1.3f) - 1.5f) < 1e-5f && views.withFieldOfView(1.7f) == 1.8f,
              "cameras: a wider field of view, within the game's widest");
        const auto refused = [&](const char* text) {
            game::RaceViews copy = views;
            try {
                game::addRaceViews(copy, text, "c");
            } catch (const std::exception&) {
                return true;
            }
            return false;
        };
        check(refused("[view.near]\nplace = [0, 1, -500]\n") && refused("[view.x]\nplace = [0, 100, 0]\n") &&
                  refused("[view.x]\non-car = true\n") && refused("field-of-view = 3\n"),
              "cameras: wrong views are refused");

        // On the car: the eye at the view's place, the car turned a quarter.
        game::ChaseCamera cam;
        cam.setViews(views);
        while (cam.view().id != "bumper") cam.nextView();
        const core::Mat4 car{{0, 0, 1, 1000, 0, 1, 0, 200, -1, 0, 0, 3000, 0, 0, 0, 1}};
        cam.update(car, 0.0f, 1.0f / 60.0f, {}, nullptr);
        const core::Vec3 eye = cam.position();
        const bool hidden = cam.hidesCar();
        game::RaceViews own = game::RaceViews::standard();
        game::addRaceViews(own, "[view.x]\non-car = true\nplace = [0, 1, 2]\ncars = { Golf = [0, 3, 4] }\n", "d");
        const game::RaceView& x = own.cycle.back();
        cam.setViews(own);
        while (cam.view().id != "x") cam.nextView();
        game::ChaseCamera::Inputs back;
        back.rearView = true;
        cam.update(car, 0.0f, 1.0f / 60.0f, {}, nullptr);
        const bool shown = !cam.hidesCar();
        cam.update(car, 0.0f, 1.0f / 60.0f, back, nullptr);
        check(shown && cam.hidesCar(), "cameras: looking back through the car hides it");
        check(x.placeOn("golf").y == 3 && x.placeOn("viper").y == 1, "cameras: a view's own place on a car");
        check(hidden && std::fabs(eye.x - 1130) < 0.01f && std::fabs(eye.y - 240) < 0.01f &&
                  std::fabs(eye.z - 3000) < 0.01f,
              "cameras: a view on the car sits where the mod puts it");
    }

    {
        // A mod's rivals (docs/port/rivals.md).
        game::RivalTuning tuning;
        game::addRivalTuning(tuning, "skill = -0.2\ncatch-up = 0\n", "a");
        game::addRivalTuning(tuning, "catch-up = 0.5\nmistakes = 0\n", "b");
        check(tuning.skill == -0.2f && tuning.catchUp == 0.5f && tuning.easeOff == 1.0f && tuning.mistakes == 0.0f,
              "rivals.toml: a later file's keys over an earlier one's");
        bool refused = false;
        try {
            game::addRivalTuning(tuning, "skill = 2\n", "c");
        } catch (const std::exception&) {
            refused = true;
        }
        check(refused, "rivals.toml: wrong values are refused");

        // Far behind the player, looking at once (a step of 20 s).
        const auto skillBehind = [](const game::RivalTuning& rivals, float& throttle) {
            game::CarNearby player;
            player.player = true;
            player.gap = 20000.0f;  // cm
            const std::vector<game::CarNearby> cars{player};
            game::Pace pace;
            game::Dice dice(1);
            game::Pace::Input in;
            in.baseSkill = 0.5f;
            in.named = true;
            in.place = 2;
            in.playerPlace = 1;
            in.cars = &cars;
            in.rivals = rivals;
            pace.update(in, dice, 21.0f, throttle);
            return pace.skill();
        };
        float usual = 1, slower = 1;
        const float original = skillBehind({}, usual), eased = skillBehind(tuning, slower);
        check(std::fabs(original - 0.85f) < 1e-5f && usual == 1.0f, "rivals: untouched, the game's catch-up");
        check(std::fabs(eased - 0.475f) < 1e-5f && std::fabs(slower - 0.95f) < 1e-5f,
              "rivals: less skill, throttle and catch-up as the mod says");

        const auto mistakesMade = [](float often) {
            game::Mistakes mistakes;
            game::Dice dice(7);
            int made = 0;
            for (int i = 0; i < 60 * 600; ++i) {
                game::DriverDecision d;
                d.steering = 0.3f;
                game::Mistakes::Input in;
                in.speed = in.forward = 30.0f;
                in.named = true;
                in.often = often;
                made += mistakes.update(d, in, dice, 1.0f / 60.0f) != game::Mistakes::Began::None;
            }
            return made;
        };
        const int none = mistakesMade(0), usualCount = mistakesMade(1), many = mistakesMade(4);
        check(none == 0 && usualCount > 0 && many > usualCount, "rivals: mistakes none, as the game's and more often");
    }

    {
        game::Accessibility a;
        check(a.argb(game::Signal::Bad, 0x80b90505) == 0x80b90505 && a.hudSize == 1.0f,
              "accessibility: the game's own");
        game::addAccessibility(a, "good = \"#40a0ff\"\n", "a");
        game::addAccessibility(a, "hud-size = 1.25\nmenu-text = 1.3\nmark-lines = true\n", "b");
        check(a.argb(game::Signal::Good, 0x8032ff32) == 0x8040a0ff &&
                  a.argb(game::Signal::Bad, 0xffff3232) == 0xffff3232 && a.hudSize == 1.25f && a.menuText == 1.3f &&
                  a.markLines,
              "accessibility: a colour changed, its alpha kept, the others the game's");
        const auto refused = [](const char* text) {
            game::Accessibility copy;
            try {
                game::addAccessibility(copy, text, "c");
            } catch (const std::exception&) {
                return true;
            }
            return false;
        };
        check(refused("good = \"green\"\n") && refused("bad = \"#12345g\"\n") && refused("hud-size = 3\n") &&
                  refused("size = 1\n") && refused("mark-lines = 1\n"),
              "accessibility: wrong values are refused");
    }

    std::printf("%s (%d failure(s))\n", failures ? "FAILED" : "passed", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
