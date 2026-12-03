#include "physics/tyre.h"

#include <algorithm>
#include <cmath>

namespace physics {

namespace {

constexpr float kEpsilon = 1.1920929e-07f;  // FLT_EPSILON, as the game adds to divisors
constexpr float kHalfPi = 1.5707964f;
constexpr float kTwoPi = 6.2831855f;

} // namespace

TyreModel TyreModel::from(const assets::DynamicsContact& c) {
    TyreModel t;
    t.lateralStiffness = c.lateralStiffness;
    t.longitudinalStiffness = c.longitudinalStiffness;
    t.longitudinalMu = c.longitudinalMu;
    t.b = c.magicB;
    t.c = c.magicC;
    t.d = c.magicD;
    t.e = c.magicE;
    t.eOverB = t.b != 0.0f ? t.e / t.b : 0.0f;
    t.setLateralMu(c.lateralMu);
    return t;
}

void TyreModel::setLateralMu(float mu) {
    lateralMu = mu;
    const float denominator = longitudinalStiffness * lateralMu;
    stiffnessRatio = denominator != 0.0f ? (lateralStiffness * longitudinalMu) / denominator : 0.0f;
}

float longitudinalSlip(float wheelAngularSpeed, float radius, float groundSpeed, float slipAngle) {
    const float alpha = std::clamp(slipAngle, -kHalfPi, kHalfPi);
    return (wheelAngularSpeed * radius) / (std::cos(alpha) * groundSpeed + kEpsilon) - 1.0f;
}

TyreForce tyreForce(const TyreModel& t, float kappa, float alpha, float load) {
    const float tanAlpha = std::tan(alpha);
    const float sy = (tanAlpha * t.lateralStiffness) / (load * t.lateralMu);
    const float sx = (kappa * t.longitudinalStiffness) / (load * t.longitudinalMu);
    const float s = std::sqrt(sy * sy + sx * sx);

    // Blends from k at no slip to 1 at full slip.
    const float blend =
        s >= kTwoPi ? 1.0f : (t.stiffnessRatio + 1.0f) * 0.5f - (1.0f - t.stiffnessRatio) * std::cos(s * 0.5f) * 0.5f;

    // The game writes B * ((1 - E) s + (E / B) atan(B s)).
    const float inner = std::atan(((1.0f - t.e) * s + std::atan(s * t.b) * t.eOverB) * t.b);
    const float force = std::sin(inner * t.c) * t.d;
    const float scale = force / (std::sqrt(kappa * kappa + blend * blend * tanAlpha * tanAlpha) + kEpsilon);

    TyreForce f;
    f.lateral = blend * scale * tanAlpha * t.lateralMu * load;
    f.longitudinal = scale * kappa * t.longitudinalMu * load;
    return f;
}

} // namespace physics
