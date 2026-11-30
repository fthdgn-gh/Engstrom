#pragma once

// The workshop's DYNAMOMETER run (docs/formats/career.md, "Dynamometer"): the
// garage car held on rollers, run up from third gear at full throttle,
// shifting up near its limiter, then coasted down; the top torque, power
// and speed read off on the way, the torque and power curve sampled in
// third gear. Stepped on the game's 1/60 s frames.

#include "core/crt_random.h"
#include "game/race/race_car.h"
#include "physics/collision_mesh.h"
#include "physics/vehicle.h"

#include <memory>
#include <string>
#include <vector>

namespace game::career {

class Dynamometer {
public:
    // `mph`: speed in mph and torque in lb·ft (else km/h and N·m). The
    // readouts' noise is drawn from `random` (the game's rand()).
    Dynamometer(const RaceCar& car, bool mph, core::CrtRandom& random);
    ~Dynamometer();

    enum class State { Ready, Initializing, Analyzing, Complete, Done };
    State state() const { return state_; }
    // SELECT on START DYNO TEST.
    void start();
    // Time passes; it runs a frame each 1/60 s.
    void step(float seconds);
    // A WARNING sound is due (third gear engaged, the run complete, the
    // results), taken once.
    bool takeWarning();

    // The readouts (whole numbers as shown).
    int rpm() const { return rpmShown_; }
    int maxRpm() const { return maxRpmShown_; }
    std::string gear() const;
    int speed() const { return speedShown_; }
    int maxSpeed() const { return maxSpeedShown_; }
    int torque() const { return torqueShown_; }
    int maxTorque() const { return whole(maxTorque_); }
    int power() const { return powerShown_; }
    int maxPower() const { return whole(maxPower_); }
    int peakPowerRpm() const { return whole(peakRpm_); }
    // The run's maxima as the car record keeps them.
    float topSpeed() const { return maxSpeed_; }
    float topTorque() const { return maxTorque_; }
    float topPower() const { return maxPower_; }

    // The curves: one sample per 74.62 rpm from 0 (third gear only).
    const std::vector<float>& torqueSamples() const { return torqueSamples_; }
    const std::vector<float>& powerSamples() const { return powerSamples_; }
    int sampleCount() const { return sampleCount_; }

    const physics::Vehicle& vehicle() const { return *vehicle_; }

private:
    static int whole(float v);
    void frame();
    void readouts();

    std::unique_ptr<physics::CollisionMesh> ground_;
    std::unique_ptr<physics::Vehicle> vehicle_;
    bool mph_;
    core::CrtRandom& random_;
    State state_ = State::Ready;
    float pending_ = 0;
    float timer_ = 0;       // INITIALIZING's 4 s
    float shiftTimer_ = 0;  // above 97 %: 2 s in a gear before the next
    bool warning_ = false;
    float topRpm_ = 0;  // the torque curve's last point
    float maxRpm_ = 0, maxSpeed_ = 0, maxTorque_ = 0, maxPower_ = 0, peakRpm_ = 0;
    int rpmShown_ = 0, maxRpmShown_ = 0, speedShown_ = 0, maxSpeedShown_ = 0, torqueShown_ = 0, powerShown_ = 0;
    float nextSample_ = 0;
    std::vector<float> torqueSamples_, powerSamples_;
    int sampleCount_ = 0;
};

} // namespace game::career
