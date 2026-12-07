// Tests for a car's damage (game::CarDamage): knocks into dents on the
// angular cell grid, the parts' damage, and what fails past which damage.
// docs/formats/damage.md. The shapes are synthetic boxes, so no game files
// are needed. The expected values pin the behaviour as ported: a change to
// any of them is a change of behaviour.
//
// Run with --print to print the trace instead of checking it.

#include "game/race/car_damage.h"
#include "game/race/part_wobble.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

using game::CarDamage;
using game::DamageShape;

// Points on a box's faces, `n` along each edge (cm, body frame).
std::vector<core::Vec3> boxPoints(core::Vec3 lo, core::Vec3 hi, int n) {
    std::vector<core::Vec3> out;
    for (int a = 0; a < n; ++a) {
        for (int b = 0; b < n; ++b) {
            const float u = float(a) / float(n - 1), v = float(b) / float(n - 1);
            const float x = lo.x + (hi.x - lo.x) * u, y = lo.y + (hi.y - lo.y) * v, z = lo.z + (hi.z - lo.z) * u;
            const float yz = lo.z + (hi.z - lo.z) * v;
            out.push_back({x, y, lo.z});
            out.push_back({x, y, hi.z});
            out.push_back({lo.x, y, yz});
            out.push_back({hi.x, y, yz});
            out.push_back({x, lo.y, z});
            out.push_back({x, hi.y, yz});
        }
    }
    return out;
}

DamageShape carShape(bool bonnet) {
    DamageShape s;
    s.meshes.push_back({DamageShape::Other, boxPoints({-90, -20, -220}, {90, 110, 220}, 9)});
    s.meshes.push_back({DamageShape::FrontBumper, boxPoints({-85, -15, 190}, {85, 40, 230}, 6)});
    s.meshes.push_back({DamageShape::RearBumper, boxPoints({-85, -15, -230}, {85, 40, -190}, 6)});
    if (bonnet) s.meshes.push_back({DamageShape::Bonnet, boxPoints({-75, 60, 60}, {75, 75, 190}, 7)});
    s.front = s.rear = true;
    s.bonnet = bonnet;
    return s;
}

struct Trace {
    std::vector<float> values;
    void add(float v) { values.push_back(v); }
    void add(bool b) { values.push_back(b ? 1.0f : 0.0f); }
};

void addState(Trace& t, const CarDamage& d) {
    t.add(d.part(DamageShape::FrontBumper));
    t.add(d.part(DamageShape::RearBumper));
    t.add(d.part(DamageShape::Bonnet));
    t.add(d.headlightsBroken());
    t.add(d.brakeLightsBroken());
    t.add(d.reversingLightBroken());
    t.add(d.steeringDamaged());
    t.add(d.pullsRight());
    t.add(d.turboBlown());
    t.add(d.nitroLeaking());
}

// The loose parts (game::PartWobble): still without damage; a knocked front
// bumper swings on its X, Y and Z axes as the car drives, held within
// +-0.03 rad, never past its rest on the positive side but by a jolt; the
// bonnet, knocked too, turns about X alone.
bool wobbleChecks() {
    DamageShape shape = carShape(true);
    shape.partNode = {true, true, true, false, false};
    shape.partOrigin = {core::Vec3{0, 10, 210}, core::Vec3{0, 10, -210}, core::Vec3{0, 70, 120}, core::Vec3{},
                        core::Vec3{}};
    CarDamage damage;
    damage.setShape(shape);
    game::PartWobble wobble;
    const float dt = 1.0f / 60.0f;
    core::Mat4 at = core::Mat4::identity();
    const auto drive = [&](int steps) {
        float most = 0, least = 0;
        for (int i = 0; i < steps; ++i) {
            at.m[11] += 3000.0f * dt;  // 30 m/s forwards
            wobble.step(at, damage, dt);
            const core::Vec3 a = wobble.angles(DamageShape::FrontBumper);
            most = std::max({most, a.x, a.y, a.z});
            least = std::min({least, a.x, a.y, a.z});
        }
        return std::pair<float, float>{least, most};
    };
    bool ok = true;
    const auto still = drive(120);
    ok &= still.first == 0.0f && still.second == 0.0f;
    // A hard knock on the nose, then on the bonnet.
    CarDamage::Knock k;
    k.impulse = 4000.0f;
    k.point = {0, 10, 225};
    k.normal = {0, 0, -1};
    damage.knock(k, false, nullptr);
    k.point = {0, 74, 150};
    k.normal = {0, -1, 0};
    damage.knock(k, false, nullptr);
    ok &= damage.looseness(DamageShape::FrontBumper) > 0.0f && damage.looseness(DamageShape::Bonnet) > 0.0f;
    const auto loose = drive(240);
    ok &= loose.first < 0.0f && loose.first >= -0.03f - 1e-6f && loose.second <= 1e-6f;
    const core::Vec3 bonnet = wobble.angles(DamageShape::Bonnet);
    ok &= bonnet.y == 0.0f && bonnet.z == 0.0f;
    std::printf("%s: loose parts swing by their damage\n", ok ? "ok  " : "FAIL");
    return ok;
}

// A saved car set up (docs/formats/damage.md, "Between races"): its damaged
// cells dent the fresh model at half their damage, this race's part starts
// clear, and the saved damage still counts towards each cell's cap.
bool replayChecks() {
    CarDamage damage;
    damage.setShape(carShape(true));
    std::array<float, game::DentGrid::kCells> cells{};
    const core::Vec3 noseAt{20, 10, 225};  // off the seam between the sides: cell (8, 5), the bumper's
    const int nose = game::dentCell(noseAt);
    cells[size_t(nose)] = 20.0f;  // full
    damage.replaySaved(cells);
    const std::vector<game::Dent> dents = damage.takeDents();
    bool ok = !dents.empty();
    float own = 0;
    for (const game::Dent& d : dents) {
        if (d.cell == nose) own += d.amount;
    }
    ok &= std::fabs(own - 10.0f) < 1e-3f;                // half its damage
    ok &= damage.cellDents()[size_t(nose)] == 0.0f;      // this race's part clear
    ok &= damage.part(DamageShape::FrontBumper) > 0.0f;  // the bumper's damage seeded
    // A knock on the full cell dents nothing more there.
    CarDamage::Knock k;
    k.impulse = 4000.0f;
    k.point = noseAt;
    k.normal = {0, 0, -1};
    damage.knock(k, false, nullptr);
    for (const game::Dent& d : damage.takeDents()) ok &= d.cell != nose;
    std::printf("%s: a saved car's damage replayed on its model\n", ok ? "ok  " : "FAIL");
    return ok;
}

// A fixed run of knocks on two cars (one AI) with the failures checked
// after each, front, rear, top and side, gentle to huge, upside down too.
Trace run(bool bonnet) {
    CarDamage a, b;
    a.setShape(carShape(bonnet));
    b.setShape(carShape(true));
    a.setReversingThreshold(0.1f);
    Trace t;
    struct K {
        float impulse;
        bool upsideDown;
        core::Vec3 point, normal;
        bool ai, withOther;
    };
    const K knocks[] = {
        {300, false, {0, 20, 215}, {0, 0, -1}, false, false},    // too weak
        {2000, false, {30, 20, 215}, {0, 0, -1}, false, false},  // front
        {2000, false, {-30, 20, 215}, {0, 0.6f, 0.8f}, true, false},
        {9000, false, {0, 25, -215}, {0, 0, 1}, false, true},           // rear, into the other car
        {50000, false, {60, 30, 210}, {0.3f, 0, -0.95f}, true, false},  // huge
        {1500, true, {0, 70, 120}, {0, -1, 0}, false, false},           // upside down on the bonnet
        {100000, false, {-80, 40, 0}, {1, 0, 0}, false, true},          // side
        {2500, false, {0, 30, -215}, {0, 0, 1}, true, false},
    };
    for (int round = 0; round < 40; ++round) {
        for (const K& k : knocks) {
            CarDamage::Knock knock;
            knock.impulse = k.impulse;
            knock.upsideDown = k.upsideDown;
            knock.point = k.point;
            knock.normal = k.normal;
            t.add(a.knock(knock, k.ai, k.withOther ? &b : nullptr) > 0.0f);  // dented
            t.add(float(a.pickContact(7)));
            float steering = 0.1f, nitro = 6.0f, turbo = 1.3f;
            a.update(steering, nitro, turbo, true, true, round % 2 == 0);
            t.add(steering);
            t.add(nitro);
            t.add(turbo);
            addState(t, a);
        }
    }
    addState(t, b);
    return t;
}

} // namespace

#include "damage_test_expected.inc"

int main(int argc, char** argv) {
    const bool print = argc > 1 && std::strcmp(argv[1], "--print") == 0;
    const Trace runs[2] = {run(true), run(false)};
    const std::vector<float>* expected[2] = {&kExpectedWithBonnet, &kExpectedWithoutBonnet};
    int failures = 0;
    for (int r = 0; r < 2; ++r) {
        const std::vector<float>& got = runs[r].values;
        if (print) {
            std::printf("const std::vector<float> %s = {\n", r == 0 ? "kExpectedWithBonnet" : "kExpectedWithoutBonnet");
            for (size_t i = 0; i < got.size(); ++i) std::printf("%.9g,%s", double(got[i]), i % 8 == 7 ? "\n" : " ");
            std::printf("};\n");
            continue;
        }
        const std::vector<float>& want = *expected[r];
        const bool sameSize = got.size() == want.size();
        size_t wrong = 0;
        for (size_t i = 0; sameSize && i < got.size(); ++i) {
            if (got[i] != want[i]) {
                if (wrong++ < 5) std::printf("  value %zu: %.9g, expected %.9g\n", i, double(got[i]), double(want[i]));
            }
        }
        const bool ok = sameSize && wrong == 0;
        std::printf("%s: damage run %s (%zu values)\n", ok ? "ok  " : "FAIL", r == 0 ? "with a bonnet" : "without one",
                    got.size());
        if (!ok) ++failures;
    }
    if (!print && !wobbleChecks()) ++failures;
    if (!print && !replayChecks()) ++failures;
    return failures == 0 ? 0 : 1;
}
