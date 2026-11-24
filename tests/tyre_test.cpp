// Tests for the game's tyre model (src/physics/tyre), with the 350Z's front
// tyre from dynamic_350z.txt.

#include "physics/tyre.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what);
        ++failures;
    }
}

bool near(float a, float b, float tolerance) {
    return std::fabs(a - b) <= tolerance;
}

} // namespace

int main() {
    assets::DynamicsContact c;
    c.lateralStiffness = 30000;
    c.longitudinalStiffness = 30000;
    c.lateralMu = 2.5f;
    c.longitudinalMu = 2.5f;
    c.magicB = 0.714f;
    c.magicC = 1.7f;
    c.magicD = 1.0f;
    c.magicE = -0.2f;
    const physics::TyreModel tyre = physics::TyreModel::from(c);
    const float load = 3700.0f;  // about a quarter of a 1515 kg car

    check(near(tyre.stiffnessRatio, 1.0f, 1e-6f), "equal stiffness and grip: k = 1");

    // No slip, no force.
    physics::TyreForce f = physics::tyreForce(tyre, 0.0f, 0.0f, load);
    check(near(f.lateral, 0.0f, 1e-3f) && near(f.longitudinal, 0.0f, 1e-3f), "no slip: no force");

    // Small slip angle: linear, about B*C*D * Cy * tan(alpha).
    const float alpha = 0.002f;
    f = physics::tyreForce(tyre, 0.0f, alpha, load);
    const float linear = tyre.b * tyre.c * tyre.d * c.lateralStiffness * std::tan(alpha);
    check(near(f.lateral, linear, linear * 0.02f), "small slip angle: cornering stiffness");

    // The lateral force peaks and is bounded by D * mu * load.
    float peak = 0.0f;
    for (float a = 0.0f; a < 1.2f; a += 0.01f) peak = std::max(peak, physics::tyreForce(tyre, 0.0f, a, load).lateral);
    const float bound = tyre.d * c.lateralMu * load;
    check(peak > bound * 0.9f && peak <= bound * 1.0001f, "lateral force peaks near D * mu * load");

    // Opposite slip, opposite force.
    const physics::TyreForce left = physics::tyreForce(tyre, 0.0f, -0.1f, load);
    const physics::TyreForce right = physics::tyreForce(tyre, 0.0f, 0.1f, load);
    check(near(left.lateral, -right.lateral, 1e-2f), "symmetric in slip angle");

    // Braking (negative slip): force backwards; combined slip lowers the side force.
    const physics::TyreForce braking = physics::tyreForce(tyre, -0.1f, 0.0f, load);
    check(braking.longitudinal < 0.0f, "braking slip: backwards force");
    const physics::TyreForce combined = physics::tyreForce(tyre, -0.1f, 0.1f, load);
    check(std::fabs(combined.lateral) < std::fabs(right.lateral), "braking while cornering: less side grip");

    // Longitudinal slip: rolling freely is 0, wheelspin positive.
    check(near(physics::longitudinalSlip(10.0f, 0.3f, 3.0f, 0.0f), 0.0f, 1e-4f), "rolling: no slip");
    check(physics::longitudinalSlip(20.0f, 0.3f, 3.0f, 0.0f) > 0.9f, "wheelspin: positive slip");

    std::printf("%s (%d failure(s))\n", failures ? "FAILED" : "passed", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
