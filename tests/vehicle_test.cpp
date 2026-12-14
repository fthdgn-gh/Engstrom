// Tests for physics::Vehicle on a flat plane, with a hand-made car shaped
// like dynamic_350z.txt and box-shaped collision meshes (no game data
// needed): driving, then hitting a wall and another car.

#include "physics/vehicle.h"
#include "game/race/drive_trace.h"
#include "game/race/player_input.h"
#include "game/race/trace_windows.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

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

    // The hull and box (ID 4) and the body contacts the 350Z has: above
    // 30 cm rigid, below a spring.
    assets::DynamicsCollider hull, box;
    hull.kind = assets::DynamicsCollider::Kind::Mesh;
    box.kind = assets::DynamicsCollider::Kind::MeshCollidee;
    hull.id = box.id = 4;
    box.mu = 0.8f;
    box.restitution = 0.0f;
    car.colliders.push_back(hull);
    car.colliders.push_back(box);
    assets::DynamicsContact rigid, spring;
    rigid.kind = assets::DynamicsContact::Kind::Rigid;
    spring.kind = assets::DynamicsContact::Kind::Spring;
    rigid.id = spring.id = 4;
    rigid.hasClippingPlane = spring.hasClippingPlane = true;
    rigid.clippingPlane = {0, 30, 0, 0, 1, 0};
    spring.clippingPlane = {0, 30, 0, 0, -1, 0};
    rigid.maxCompression = 0.05f;
    spring.maxCompression = 0.1f;
    rigid.mu = spring.mu = 0.8f;
    rigid.restitution = 0.0f;
    spring.restitution = -1.0f;
    spring.stiffness = 10000.0f;
    spring.weightDistribution = 0.25f;
    car.contacts.push_back(rigid);
    car.contacts.push_back(spring);
    return car;
}

// A box as a collision mesh (cm): 12 outward triangles; with a sphere tree
// of a root and one leaf for a hull.
assets::CollisionShape makeBox(core::Vec3 lo, core::Vec3 hi, bool tree) {
    assets::CollisionShape s;
    for (int i = 0; i < 8; ++i) {
        s.points.push_back({(i & 1) ? hi.x : lo.x, (i & 2) ? hi.y : lo.y, (i & 4) ? hi.z : lo.z});
    }
    // Faces as corner quads and their outward normals.
    const int quads[6][4] = {{0, 4, 6, 2}, {1, 3, 7, 5}, {0, 1, 5, 4}, {2, 6, 7, 3}, {0, 2, 3, 1}, {4, 5, 7, 6}};
    const float normals[6][3] = {{-1, 0, 0}, {1, 0, 0}, {0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}};
    for (int f = 0; f < 6; ++f) {
        const int* q = quads[f];
        for (const auto& tri : {std::array<int, 3>{q[0], q[1], q[2]}, std::array<int, 3>{q[0], q[2], q[3]}}) {
            assets::CollisionShapeTriangle t;
            t.vertices = {uint32_t(tri[0]), uint32_t(tri[1]), uint32_t(tri[2])};
            t.normal = {normals[f][0], normals[f][1], normals[f][2]};
            s.triangles.push_back(t);
        }
    }
    s.minY = lo.y;
    if (tree) {
        const core::Vec3 c = (lo + hi) * 0.5f, half = (hi - lo) * 0.5f;
        assets::CollisionShapeNode root, leaf;
        root.centre = leaf.centre = {c.x, c.y, c.z};
        root.radius = leaf.radius = std::sqrt(core::dot(half, half));
        root.child = 1;
        leaf.count = 12;
        s.nodes = {root, leaf};
        for (uint32_t i = 0; i < 12; ++i) s.indices.push_back(i);
    }
    return s;
}

physics::VehicleShapes makeShapes() {
    physics::VehicleShapes shapes;
    shapes.hull = makeBox({-85, 12, -210}, {85, 125, 215}, true);
    shapes.collidee = makeBox({-88, 10, -215}, {88, 130, 220}, false);
    return shapes;
}

// A 4 km square of flat ground at y = 0; with `wallZ`, a wall across it at
// z = wallZ facing -z (an edge chain of two points).
physics::CollisionMesh makeGround(float wallZ = 0.0f, float halfSize = 200000.0f) {
    assets::TrackCollision c;
    c.surfaces.resize(1);
    const float h = halfSize;
    c.vertices = {{-h, 0, -h}, {h, 0, -h}, {h, 0, h}, {-h, 0, h}};
    assets::CollisionTriangle a, b;
    a.vertices = {0, 2, 1};
    b.vertices = {0, 3, 2};
    a.normal = b.normal = {0, 1, 0};
    c.triangles = {a, b};
    if (wallZ != 0.0f) {
        assets::CollisionEdge from, to;
        from.point = {-20000, 0, wallZ, 1};
        to.point = {20000, 0, wallZ, 1};
        from.normal = {0, 0, -1, 1};
        to.normal = {0, 0, -1, 0.5f};  // ends the chain
        c.edges = {from, to};
    }
    return physics::CollisionMesh(c, 20000.0f);
}

void run(physics::Vehicle& car, const physics::CollisionMesh& ground, const physics::VehicleControls& c,
         float seconds) {
    for (float t = 0; t < seconds; t += 1.0f / 60.0f) car.step(1.0f / 60.0f, c, &ground);
}

// A steady corner at `kmh` (a part stick through the game's input shaping,
// the 350Z's SteeringFactor 1.5), holding the speed with the throttle, then
// a full lift while still steering. Prints how the car responds; returns the front
// axle's share of the tyre load before and during the lift.
struct LiftOff {
    float frontShareBefore = 0, frontShareLift = 0;
};
LiftOff liftOff(const physics::CollisionMesh& plain, float kmh, float stick) {
    physics::Vehicle car(makeCar());
    car.place({0, 2, -2400000}, 0.0f);
    game::PlayerInput input(1.5f);
    const float dt = 1.0f / 60.0f, target = kmh / 3.6f;
    float lastHeading = 0;
    auto heading = [&] {
        const core::Mat4 m = car.placement();
        return std::atan2(m.m[2], m.m[10]);
    };
    auto drive = [&](float steer, bool lift, float seconds, float& yaw, float& front, float& rear, float& speed) {
        yaw = front = rear = speed = 0;
        int n = 0;
        for (float t = 0; t < seconds; t += dt) {
            game::PlayerInput::Raw raw;
            raw.steering = steer;
            raw.throttle = lift ? 0.0f : std::clamp(0.4f + (target - car.forwardSpeed()) * 0.5f, 0.0f, 1.0f);
            const physics::VehicleControls c = input.update(raw, car, dt);
            car.step(dt, c, &plain);
            const float h = heading();
            const float rate = std::remainder(h - lastHeading, 6.2831853f) / dt;
            lastHeading = h;
            if (t >= seconds - 0.5f) {  // the last half second
                yaw += rate;
                front += car.wheelInfo(0).load + car.wheelInfo(1).load;
                rear += car.wheelInfo(2).load + car.wheelInfo(3).load;
                speed += car.forwardSpeed();
                ++n;
            }
        }
        yaw /= float(n), front /= float(n), rear /= float(n), speed /= float(n);
    };
    float yaw, front, rear, speed;
    drive(0.0f, false, 25.0f, yaw, front, rear, speed);  // up to speed, straight
    lastHeading = heading();
    drive(stick, false, 3.0f, yaw, front, rear, speed);  // steady corner
    LiftOff r;
    r.frontShareBefore = front / (front + rear);
    std::printf("  %3.0f km/h corner: yaw %5.1f deg/s, %.2f g sideways, front %.0f N / rear %.0f N (front %.0f%%)\n",
                speed * 3.6f, yaw * 57.29578f, yaw * speed / 9.81f, front, rear, 100.0f * r.frontShareBefore);
    // The lift, sampled over its first half second and its second.
    float yaw1, front1, rear1, speed1;
    drive(stick, true, 0.5f, yaw1, front1, rear1, speed1);
    r.frontShareLift = front1 / (front1 + rear1);
    std::printf("            lift 0-0.5 s: yaw %5.1f deg/s (%+.0f%%), front %.0f N / rear %.0f N (front %.0f%%)\n",
                yaw1 * 57.29578f, 100.0f * (yaw1 / yaw - 1.0f), front1, rear1, 100.0f * r.frontShareLift);
    drive(stick, true, 0.5f, yaw1, front1, rear1, speed1);
    std::printf("            lift 0.5-1 s: yaw %5.1f deg/s (%+.0f%%), front %.0f N / rear %.0f N, %.0f km/h\n",
                yaw1 * 57.29578f, 100.0f * (yaw1 / yaw - 1.0f), front1, rear1, speed1 * 3.6f);
    return r;
}

// Driven straight at a steady `target` m/s on `plain`: the tyres' total load
// and the rear axle's (N, the last second's mean).
struct Loads {
    float total = 0, rear = 0, speed = 0;
};
Loads steadyLoads(const assets::CarDynamics& dynamics, const physics::CollisionMesh& plain, float target) {
    physics::Vehicle car(dynamics);
    car.place({0, 2, -2400000}, 0.0f);
    const float dt = 1.0f / 60.0f;
    Loads l;
    int n = 0;
    for (float t = 0; t < 30.0f; t += dt) {
        physics::VehicleControls c;
        c.throttle = std::clamp(0.4f + (target - car.forwardSpeed()) * 0.5f, 0.0f, 1.0f);
        car.step(dt, c, &plain);
        if (t >= 29.0f) {
            float all = 0;
            for (int w = 0; w < 4; ++w) all += car.wheelInfo(w).load;
            l.total += all;
            l.rear += car.wheelInfo(2).load + car.wheelInfo(3).load;
            l.speed += car.forwardSpeed();
            ++n;
        }
    }
    l.total /= float(n), l.rear /= float(n), l.speed /= float(n);
    return l;
}

core::Vec3 origin(const physics::Vehicle& car) {
    const core::Mat4 m = car.placement();
    return {m.m[3], m.m[7], m.m[11]};
}

// The y of the car's up axis: 1 upright, below 0 on its roof.
float upY(const physics::Vehicle& car) {
    return car.placement().m[5];
}

} // namespace

int main() {
    // HandbrakeMu as the game reads it: over 100 and under 10000 becomes 10000.
    {
        std::string text = "[BeginCar]\n";
        for (const char* mu : {"0", "100", "4000", "10000", "15000"})
            text += std::string("[BeginWheel]\nHandbrakeMu ") + mu + "\n[EndWheel]\n";
        text += "[EndCar]\n";
        const assets::CarDynamics d = assets::parseCarDynamics(text, "test");
        const float want[] = {0.0f, 100.0f, 10000.0f, 10000.0f, 15000.0f};
        bool ok = d.wheels.size() == 5;
        for (size_t i = 0; ok && i < 5; ++i) ok = d.wheels[i].handbrakeMu == want[i];
        check(ok, "HandbrakeMu: 0 and 100 kept, 4000 read as 10000, 10000 and 15000 kept");
    }

    // The spin limit goes through the inertia of the orientation it is
    // given (the stage evaluated before): the same world spin about x is
    // cut at 4 pi with the car level, and kept with the car turned a
    // quarter about y, where world x is its stiffer body z.
    {
        const core::Vec3 invInertia{1.0f / 1000, 1.0f / 2000, 1.0f / 3000};
        const core::Vec3 l{20000, 0, 0};  // 20 rad/s about world x when level
        const core::Vec3 level = physics::limitSpin(l, invInertia, 1, 0, 0, 0);
        const float h = std::sqrt(0.5f);
        const core::Vec3 turned = physics::limitSpin(l, invInertia, h, 0, h, 0);
        check(std::fabs(level.x - 12566.371f) < 1.0f && std::fabs(level.y) < 1e-3f && std::fabs(level.z) < 1e-3f,
              "spin limit: 20 rad/s about x cut to 4 pi through the level inertia");
        check(std::fabs(turned.x - 20000.0f) < 1.0f && std::fabs(turned.z) < 1e-2f,
              "spin limit: the same momentum kept through a quarter-turned inertia (6.7 rad/s)");
    }

    const physics::CollisionMesh ground = makeGround();

    // J1CustomCars' gearboxes: 7 and 8 forward gears driven (the game's
    // change stops at the 6th), and ShiftTime the clutch's take-up.
    {
        assets::CarDynamics eight = makeCar();
        eight.forwardGearRatios = {3.8f, 2.6f, 1.9f, 1.5f, 1.2f, 1.0f, 0.85f, 0.7f};
        physics::Vehicle car(eight);
        car.automatic = false;
        car.setGear(9);
        const bool top = car.gear() == 9;
        car.setGear(10);
        check(top && car.gear() == 9, "gears: the 8th driven, nothing past it");
        physics::Vehicle six(makeCar());
        six.automatic = false;
        six.setGear(9);
        check(six.gear() == 7, "gears: a 6-speed stops at its 6th");

        // Seconds from an upshift until the clutch locks, on the ground
        // with full throttle.
        const auto lockTime = [&](const assets::CarDynamics& d) {
            physics::Vehicle v(d);
            v.automatic = false;
            v.place({0, 2, -2400000}, 0.0f);
            const float dt = 1.0f / 60.0f;
            physics::VehicleControls c;
            c.throttle = 1.0f;
            v.setGear(2);
            for (int i = 0; i < 120; ++i) v.step(dt, c, &ground);
            v.setGear(3);
            float t = 0;
            while (!v.clutchLocked() && t < 3.0f) {
                v.step(dt, c, &ground);
                t += dt;
            }
            return t;
        };
        const float stock = lockTime(makeCar());
        assets::CarDynamics quick = makeCar();
        quick.shift.seconds = 0.1f;
        const float dual = lockTime(quick);
        check(stock > 0.38f && stock < 0.42f, "shift: an upshift's clutch takes 0.4 s (the game's)");
        check(dual > 0.08f && dual < 0.12f, "shift: ShiftTime 0.1 takes 0.1 s");
        assets::CarDynamics varied = makeCar();
        varied.shift.from = 0.2f;
        varied.shift.to = 0.3f;
        const float slow = lockTime(varied), again = lockTime(varied);
        check(slow > 0.58f && slow < 0.72f && slow == again,
              "shift: ShiftTimeVariation adds 0.2..0.3 s, the same draws each run");
    }

    // Spin limits: however hard it is turned, a car spins at most 4 pi rad/s
    // about x and z and 1.5 pi about y (one axis at a time, so the car's
    // axes stay the world's).
    {
        const auto spun = [&](core::Vec3 torque) {
            physics::Vehicle air(makeCar());
            air.place({0, 50000, 0}, 0.0f);
            air.addExternalForce({0, 0, 0}, torque);
            air.step(1.0f / 60.0f, physics::VehicleControls{}, &ground);
            return air.localAngularVelocity();
        };
        const core::Vec3 roll = spun({1e7f, 0, 0}), yaw = spun({0, 1e7f, 0});
        std::printf("  spun hard: %.3f about x, %.3f about y rad/s\n", roll.x, yaw.y);
        check(std::fabs(std::fabs(roll.x) - 12.566371f) < 0.01f && std::fabs(std::fabs(yaw.y) - 4.712389f) < 0.01f,
              "spin limits: 4 pi about x, 1.5 pi about y");
    }

    physics::Vehicle car(makeCar());
    car.place({0, 2, 0}, 0.0f);

    // Settles on its springs and stays put.
    run(car, ground, {}, 3.0f);
    const core::Vec3 rest = origin(car);
    std::printf("  at rest: origin y %.2f cm, speed %.3f m/s, front compression %.3f m\n", rest.y,
                std::sqrt(core::dot(car.velocity(), car.velocity())), car.wheelInfo(0).compression);
    check(std::fabs(rest.y) < 5.0f, "rests with its origin near the ground");
    check(std::sqrt(core::dot(car.velocity(), car.velocity())) < 0.05f, "stays still with no input");
    check(car.wheelInfo(0).contact && car.wheelInfo(3).contact, "all wheels touch");

    // Full throttle.
    physics::VehicleControls go;
    go.throttle = 1.0f;
    run(car, ground, go, 5.0f);
    const float speed = car.forwardSpeed();
    std::printf("  after 5 s full throttle: %.1f km/h, gear %d, %.0f rpm\n", speed * 3.6f, car.gear() - 1, car.rpm());
    check(speed > 20.0f, "accelerates past 72 km/h in 5 s");
    check(car.gear() > 2, "the automatic gearbox shifts up");
    check(std::fabs(origin(car).x - rest.x) < 100.0f, "drives straight");

    // A custom spoiler's airfoil (0.25 N per (m/s)^2 down, 1.5 m behind):
    // at a steady 40 m/s the tyres carry its 400 N more, most of it behind.
    {
        const physics::CollisionMesh plain = makeGround(0.0f, 2500000.0f);
        assets::CarDynamics winged = makeCar();
        winged.airfoils.push_back({{0, 0, -1.5f}, {0, -0.25f, 0}, 0});
        const Loads plainCar = steadyLoads(makeCar(), plain, 40.0f), wingCar = steadyLoads(winged, plain, 40.0f);
        const float expected = 0.25f * wingCar.speed * wingCar.speed;
        std::printf("  spoiler at %.1f m/s: +%.0f N on the tyres (expected %.0f), rear +%.0f N\n", wingCar.speed,
                    wingCar.total - plainCar.total, expected, wingCar.rear - plainCar.rear);
        check(std::fabs((wingCar.total - plainCar.total) - expected) < 0.1f * expected,
              "a spoiler's downforce reaches the tyres");
        check(wingCar.rear - plainCar.rear > 0.5f * expected, "mostly on the rear axle");
    }

    // Flat out for a minute on a 50 km plain: air drag (DragCoefficient
    // 1.55, the game's default) holds it to a top speed.
    {
        const physics::CollisionMesh plain = makeGround(0.0f, 2500000.0f);
        physics::Vehicle flat(makeCar());
        flat.place({0, 2, -2400000}, 0.0f);
        run(flat, plain, {}, 1.0f);
        run(flat, plain, go, 50.0f);
        const float at50 = flat.forwardSpeed();
        run(flat, plain, go, 10.0f);
        const float at60 = flat.forwardSpeed();
        std::printf("  flat out: %.1f km/h after 50 s, %.1f km/h after 60 s, gear %d, %.0f rpm\n", at50 * 3.6f,
                    at60 * 3.6f, flat.gear() - 1, flat.rpm());
        check(at60 * 3.6f < 280.0f, "air drag keeps it under 280 km/h");
        check(std::fabs(at60 - at50) < 0.02f * at60, "and it has stopped gaining speed");
    }

    // Brake to a stop.
    physics::VehicleControls stop;
    stop.brake = 1.0f;
    run(car, ground, stop, 6.0f);
    std::printf("  after braking: %.2f m/s\n", car.forwardSpeed());
    check(std::fabs(car.forwardSpeed()) < 0.5f, "brakes to a stop");

    // Steer right while driving: turns towards +x.
    car.place({0, 2, 0}, 0.0f);
    run(car, ground, {}, 1.0f);
    run(car, ground, go, 3.0f);
    physics::VehicleControls turn = go;
    turn.throttle = 0.3f;
    turn.steering = 0.1f;  // about 3.4 degrees of lock at 80 km/h
    run(car, ground, turn, 2.0f);
    const core::Mat4 m = car.placement();
    std::printf("  after turning: nose (%.2f, %.2f), x %.0f cm\n", m.m[2], m.m[10], origin(car).x);
    check(m.m[2] > 0.2f, "steering right turns the nose towards +x");
    check(m.m[5] > 0.95f, "stays upright");

    // With a hull: rests on its wheels, the body touching nothing.
    const physics::CollisionMesh walled = makeGround(3000.0f);
    physics::Vehicle hulled(makeCar(), {}, makeShapes());
    hulled.place({0, 2, 0}, 0.0f);
    run(hulled, walled, {}, 3.0f);
    check(std::fabs(origin(hulled).y - rest.y) < 1.0f, "a hull does not change the ride height");
    check(hulled.bodyContacts().rigid + hulled.bodyContacts().spring == 0, "no body contacts at rest");

    // Into the wall 30 m ahead at full throttle: stops at it, upright.
    float furthest = -1e30f, impact = 0.0f;
    bool touched = false;
    for (float t = 0; t < 8.0f; t += 1.0f / 60.0f) {
        const float before = hulled.forwardSpeed();
        hulled.step(1.0f / 60.0f, go, &walled);
        furthest = std::max(furthest, origin(hulled).z + 215.0f);
        if (!touched && hulled.bodyContacts().rigid > 0) {
            touched = true;
            impact = before;
        }
    }
    const float nose = origin(hulled).z + 215.0f;
    std::printf(
        "  wall: hit at %.1f km/h, nose reached z %.0f cm (wall at 3000), rests at %.0f, now %.2f m/s, "
        "up %.2f\n",
        impact * 3.6f, furthest, nose, hulled.forwardSpeed(), upY(hulled));
    check(touched && impact > 10.0f, "reaches the wall fast");
    // A hit is found after the step that made it: up to one step's travel in.
    check(furthest < 3000.0f + impact * 100.0f / 60.0f, "goes no further into the wall than one step");
    check(nose < 3000.0f + 6.0f, "is pushed back out to within MaxCompression");
    check(std::fabs(hulled.forwardSpeed()) < 3.0f, "is stopped by it");
    check(upY(hulled) > 0.9f, "stays upright after the hit");

    // Two cars head on, 20 m apart: they hit, push each other, never pass.
    const physics::CollisionMesh open = makeGround();
    physics::Vehicle a(makeCar(), {}, makeShapes()), b(makeCar(), {}, makeShapes());
    a.place({0, 2, 0}, 0.0f);
    b.place({0, 2, 2000}, 3.14159265f);
    const std::vector<physics::Vehicle*> both = {&a, &b};
    for (float t = 0; t < 1.0f; t += 1.0f / 60.0f) {
        a.step(1.0f / 60.0f, {}, &open, both);
        b.step(1.0f / 60.0f, {}, &open, both);
    }
    float closest = 1e30f, closing = 0.0f;
    int carContacts = 0;
    for (float t = 0; t < 4.0f; t += 1.0f / 60.0f) {
        const float speeds = a.forwardSpeed() + b.forwardSpeed();
        a.step(1.0f / 60.0f, go, &open, both);
        b.step(1.0f / 60.0f, go, &open, both);
        closest = std::min(closest, origin(b).z - origin(a).z);
        const int now = a.bodyContacts().withCars + b.bodyContacts().withCars;
        if (now > 0 && carContacts == 0) closing = speeds;
        carContacts += now;
    }
    std::printf(
        "  cars: met closing at %.1f km/h, origins came within %.0f cm (boxes touch at 430), "
        "%d car contacts, up %.2f / %.2f\n",
        closing * 3.6f, closest, carContacts, upY(a), upY(b));
    check(carContacts > 0, "the cars touch");
    check(closest > 300.0f, "they do not pass through each other");
    check(origin(b).z > origin(a).z, "each stays on its side");
    check(upY(a) > 0.5f && upY(b) > 0.5f, "both stay on their wheels");

    // Lifting off in a corner (keyboard steering): load moves to the front.
    {
        const physics::CollisionMesh plain = makeGround(0.0f, 2500000.0f);
        for (float kmh : {120.0f, 180.0f}) {
            const LiftOff r = liftOff(plain, kmh, 0.25f);
            check(r.frontShareLift > r.frontShareBefore, "lifting off moves load to the front");
        }
    }

    // The fidelity check's own check (docs/port/fidelity.md): a drive of
    // this car as a trace, every step, compared window by window with the
    // same car comes out at zero, with its velocities and without.
    {
        const physics::CollisionMesh plain = makeGround(0.0f, 2500000.0f);
        physics::Vehicle car(makeCar());
        car.place({0, 0, 0}, 0.0f);
        car.automatic = false;
        const physics::Vehicle prototype = car;
        game::DriveTrace trace;
        trace.car = "test";
        trace.route = "plain";
        for (int k = 0; k < 6 * 60; ++k) {
            const float t = float(k) / 60.0f;
            game::TraceSample s;
            s.time = t;
            const physics::Vehicle::Motion m = car.motion();
            s.centre = m.centre;
            s.orientation = m.orientation;
            s.hasVelocity = true;
            s.localVelocity = m.localVelocity;
            s.localAngularVelocity = m.localAngularVelocity;
            s.wheelSpin = car.wheelSpins();
            s.rpm = car.rpm();
            s.gear = t < 2.5f ? 2 : 3;
            if (car.gear() != s.gear) car.setGear(s.gear);
            s.clutch = car.clutchLocked() ? 1.0f : car.clutchInUse() ? car.clutchEngage() : 0.0f;
            s.controls.throttle = t < 4.0f ? 1.0f : 0.0f;
            s.controls.steering = t > 3.0f && t < 5.0f ? 0.5f : 0.0f;
            s.controls.brake = t > 4.5f ? 0.6f : 0.0f;
            car.step(1.0f / 60.0f, s.controls, &plain);
            car.limitTilt();
            car.scrape(1.0f / 60.0f);
            trace.samples.push_back(s);
        }
        const auto worst = [](const std::vector<game::WindowError>& ws) {
            float w = 0;
            for (const game::WindowError& e : ws) w = std::max(w, e.position);
            return w;
        };
        const std::vector<game::WindowError> exact = game::compareWindows(trace, prototype, &plain);
        check(exact.size() > 15 && worst(exact) < 0.5f, "a trace of the car's own drive: its windows match");

        std::string error;
        const auto back = game::parseDriveTrace(game::formatDriveTrace(trace), &error);
        check(back && back->samples.size() == trace.samples.size() && back->car == "test" &&
                  std::fabs(back->samples[100].centre.z - trace.samples[100].centre.z) < 1e-3f &&
                  back->samples[200].gear == 3 && back->samples[250].controls.steering == 0.5f,
              "a drive trace reads back as written");

        game::DriveTrace guessed = trace;
        for (game::TraceSample& s : guessed.samples) s.hasVelocity = false;
        game::fillVelocities(guessed);
        const game::TraceSample &a = guessed.samples[240], &b = trace.samples[240];  // turning at speed
        check(std::fabs(a.localVelocity.z - b.localVelocity.z) < 0.05f &&
                  std::fabs(a.localAngularVelocity.y - b.localAngularVelocity.y) < 0.02f,
              "velocities made from the samples around match the car's");
        check(worst(game::compareWindows(guessed, prototype, &plain)) < 5.0f,
              "... and its windows match within a few cm without them");
    }

    std::printf("%s (%d failure(s))\n", failures ? "FAILED" : "passed", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
