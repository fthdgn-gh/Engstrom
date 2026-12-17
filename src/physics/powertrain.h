#pragma once

// A car's engine, clutch and gearbox, and how they couple to the driven
// wheels: the torque the engine makes and loses, the clutch pulling away
// and locking, the engine and wheels turning together once it has locked.
// docs/formats/car-dynamics.md, "Wheels and drivetrain", "Clutch and
// gearbox" and "Upgrades".
//
// Units: engine and wheel speeds in rad/s, torques in N m.

#include "assets/car/car_dynamics.h"

#include <algorithm>

#include <vector>

namespace physics {

// The engine: its torque curve, the turbo's spool, the rev limits.
class Engine {
public:
    Engine() = default;
    explicit Engine(const assets::CarDynamics& car);

    bool hasCurve() const { return !curveSpeed_.empty(); }
    float idleSpeed() const { return hasCurve() ? curveSpeed_.front() : 0.0f; }  // the curve's first point
    float topSpeed() const { return hasCurve() ? curveSpeed_.back() : 0.0f; }    // its last
    // The highest engine speed: the curve's last point, raised 1.45x by nitro.
    float limit(bool nitro) const { return topSpeed() * (nitro ? 1.45f : 1.0f); }
    float inertia() const { return inertia_; }
    float powerRangeMin() const { return powerRangeMin_; }  // rpm
    float powerRangeMax() const { return powerRangeMax_; }  // rpm

    // How far a turbo has spooled at `rpm`, 0..1 (0 with no turbo, factor 1).
    float spool(float rpm, float turbo) const;

    struct Demand {
        float throttle = 0;       // after the driving aids
        bool combustion = false;  // the clutch lets the engine pull
        float turbo = 1;          // torque factor at full boost
        bool nitro = false;       // nitro firing (raises the rev limit)
        float nitroFactor = 1;    // torque factor while it fires with nitro left
        bool nitroLeft = false;
    };
    // The torque on the crank at engine speed `speed`: combustion times the
    // turbo and nitro factors, less engine braking off the throttle.
    float torque(float speed, const Demand& d) const;

private:
    float curveFactor(float speed, bool nitro) const;  // the torque curve, interpolated

    std::vector<float> curveSpeed_, curveFactor_;  // rad/s, factor of maxTorque
    float maxTorque_ = 0, inertia_ = 0;
    float powerRangeMin_ = 0, powerRangeMax_ = 0;
};

// The clutch: open, slipping while the car pulls away (or after a shift),
// then locked.
class Clutch {
public:
    enum class State { Open, Slipping, Locked };

    State state() const { return state_; }
    bool engaged() const { return state_ != State::Open; }  // slipping or locked
    bool slipping() const { return state_ == State::Slipping; }
    bool locked() const { return state_ == State::Locked; }
    float engagement() const { return engagement_; }  // 0..1

    void open() {
        state_ = State::Open;
        engagement_ = 0.0f;
    }
    // A gear change: an engaged clutch slips again from nothing.
    void shifted() {
        if (!engaged()) return;
        state_ = State::Slipping;
        engagement_ = 0.0f;
    }
    // After each physics step. Pressing the throttle takes up an open clutch;
    // off the throttle at idle revs it opens. While slipping it engages at
    // `rate` a second and locks once nearly full.
    void update(bool throttle, bool idling, float rate, float seconds);
    // Put so (a drive trace's state): 0 open, 1 locked, between slipping.
    void setEngagement(float engagement) {
        engagement_ = std::clamp(engagement, 0.0f, 1.0f);
        state_ = engagement_ <= 0.0f ? State::Open : engagement_ >= 1.0f ? State::Locked : State::Slipping;
    }

private:
    State state_ = State::Open;
    float engagement_ = 0;
};

// The gearbox: the game's gear index (0 reverse, 1 neutral, 2.. first on)
// and its ratio.
class Gearbox {
public:
    Gearbox() = default;
    explicit Gearbox(const assets::CarDynamics& car);

    int gear() const { return gear_; }
    int previousGear() const { return previous_; }
    int count() const { return int(forwardRatios_.size()) + 2; }
    int forwardCount() const { return int(forwardRatios_.size()); }
    bool inGear() const { return gear_ != 1; }
    float ratio() const { return ratio_; }
    float inverseRatio() const { return inverseRatio_; }
    // Returns false when it was already in that gear.
    bool select(int gear);
    void reset() { gear_ = previous_ = -1; }

private:
    std::vector<float> forwardRatios_;
    float reverseRatio_ = 0;
    int gear_ = 2, previous_ = 2;
    float ratio_ = 0, inverseRatio_ = 0;
};

// What the drivetrain needs of one wheel.
struct DrivenWheel {
    bool driven = false;
    float finalDrive = 0, inverseFinalDrive = 0, inertia = 0;
};

// The engine and the driven wheels through the clutch and gearbox, for one
// evaluation of the car's forces.
struct Coupling {
    // With the clutch locked in gear the wheels' torques reach the engine;
    // slipping, the clutch passes torque between the engine and each driven
    // wheel by how far their speeds differ. Adds to `engineTorque` and the
    // wheels' `wheelTorque`.
    static void transmit(const Clutch& clutch, const Gearbox& box, const std::vector<DrivenWheel>& wheels,
                         float engineSpeed, const float* wheelSpeed, float& engineTorque, float* wheelTorque);
    // The engine's angular acceleration: locked in gear, the driven wheels'
    // inertia is added to the engine's (not squared by the ratios, as the
    // game sums it).
    static float engineAcceleration(const Clutch& clutch, const Gearbox& box, const Engine& engine,
                                    const std::vector<DrivenWheel>& wheels, float engineTorque);
    // Locked in gear, the driven wheels turn with the engine.
    static void lockWheels(const Clutch& clutch, const Gearbox& box, const std::vector<DrivenWheel>& wheels,
                           float engineSpeed, float* wheelSpeed);
};

} // namespace physics
