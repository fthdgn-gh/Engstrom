#pragma once

// The game's tyre model: a combined-slip Pacejka "Magic Formula"
// (docs/formats/car-dynamics.md, "Tyre model").
// Parameters come from a [BeginTyreContact] block of dynamic_<car>.txt.

#include "assets/car/car_dynamics.h"
#include "core/math.h"

namespace physics {

// A tyre's constants, prepared as the game does at [EndTyreContact].
struct TyreModel {
    float lateralStiffness = 0, longitudinalStiffness = 0;  // Cy, Cx
    float lateralMu = 0, longitudinalMu = 0;                // muy, mux
    float b = 0, c = 0, d = 0, e = 0;                       // Magic Formula
    float eOverB = 0;                                       // E / B
    float stiffnessRatio = 0;                               // k = (Cy * mux) / (Cx * muy)

    static TyreModel from(const assets::DynamicsContact& contact);
    // A new lateral grip, the combined-slip constant with it.
    void setLateralMu(float mu);
};

struct TyreForce {
    float longitudinal = 0;  // along the wheel's heading (N), + forwards
    float lateral = 0;       // across it (N)
};

// Longitudinal slip: (wheel speed * radius) / (ground speed *
// cos(slip angle)) - 1. The slip angle is clamped to +-90 degrees.
float longitudinalSlip(float wheelAngularSpeed, float radius, float groundSpeed, float slipAngle);

// Tyre force for longitudinal slip `kappa`, slip angle `alpha`
// (radians) and normal load `load` (N).
//
//   sy = tan(alpha) * Cy / (load * muy),  sx = kappa * Cx / (load * mux)
//   s  = |(sx, sy)|
//   F  = D * sin(C * atan((1 - E) * B * s + E * atan(B * s)))
//   c  = 1 for s >= 2 pi, else (k + 1) / 2 - (1 - k) * cos(s / 2) / 2
//   lateral      = F * c * tan(alpha) * muy * load / |(kappa, c tan(alpha))|
//   longitudinal = F * kappa * mux * load / |(kappa, c tan(alpha))|
TyreForce tyreForce(const TyreModel& tyre, float kappa, float alpha, float load);

// A wheel's contact with the ground: its suspension ray (one per wheel), the
// spring on it, the tyre model, and what the ray found this frame.
class Vehicle;

struct TyreContact {
    int wheel = -1;
    core::Vec3 point, end;  // ray, body frame relative to the centre of gravity (m)
    float maxCompression = 0, mu = 0, stiffness = 0, damping = 0, restitution = 0;
    float surfaceMu = 1;  // the track surface under it (CollisionSurface::mu)
    int surfaceType = 0;  // ... and its type
    TyreModel model;
    bool hit = false;
    // Where the hit came in this step's list of tyre hits (0 = first). The
    // game reads a contact's "driven" flag, for the spinning-tyre grip and for
    // traction control, from the wheel at this place, not from its own wheel.
    int listIndex = -1;
    core::Vec3 groundPoint, groundNormal;  // world (m)
    // Resting on another car's box instead of the track: that car (its
    // velocity is the ground's) and its box's Restitution; 0: the track.
    Vehicle* other = nullptr;
    float otherRestitution = 0;
    // Results of the last evaluation.
    float slip = 0, groundSpeed = 0;
};

} // namespace physics
