#include "game/career/career_dyno.h"

#include "assets/track/track_collision.h"

#include <algorithm>
#include <cmath>

namespace game::career {

namespace {

constexpr float kFrame = 1.0f / 60.0f;
constexpr float kRpmStep = 74.62f;              // the graph: one sample per this many rpm
constexpr float kRadToRpm = 9.5493f;            // the game's constant
constexpr float kPowerFactor = 0.00048103448f;  // torque x rad/s to bhp
constexpr int kThirdGear = 4;                   // the gear index: R 0, N 1, first 2

// A flat floor under the rollers.
physics::CollisionMesh flatGround() {
    assets::TrackCollision c;
    c.surfaces.resize(1);
    const float h = 20000.0f;
    c.vertices = {{-h, 0, -h}, {h, 0, -h}, {h, 0, h}, {-h, 0, h}};
    assets::CollisionTriangle a, b;
    a.vertices = {0, 2, 1};
    b.vertices = {0, 3, 2};
    a.normal = b.normal = {0, 1, 0};
    c.triangles = {a, b};
    return physics::CollisionMesh(c, 20000.0f);
}

// The dynamometer's car: traction control on (every frame, in the game) and
// no air drag nor airfoils (its DragCoefficient reads 0 on the rollers, 1.55
// in a race, and its airfoil list is empty).
assets::CarDynamics onRollers(assets::CarDynamics d) {
    d.asr = true;
    d.dragCoefficient = 0.0f;
    d.airfoils.clear();
    return d;
}

} // namespace

int Dynamometer::whole(float v) {
    // Open: the game truncates or rounds as a CPU flag says; the port rounds.
    return int(std::nearbyint(v));
}

Dynamometer::Dynamometer(const RaceCar& car, bool mph, core::CrtRandom& random)
    : ground_(std::make_unique<physics::CollisionMesh>(flatGround())),
      vehicle_(std::make_unique<physics::Vehicle>(onRollers(car.dynamics), car.upgrades, car.shapes)),
      mph_(mph),
      random_(random) {
    vehicle_->place({0, 0, 0}, 0.0f);
    vehicle_->automatic = false;
    topRpm_ = vehicle_->curveTopRpm();
    // The curves start at 0 rpm: empty samples up to the torque curve's
    // first point.
    sampleCount_ = whole(topRpm_ / kRpmStep) + 10;
    const float first = vehicle_->curveBottomRpm();
    for (float c = 0; c < first; c += kRpmStep) {
        torqueSamples_.push_back(0);
        powerSamples_.push_back(0);
    }
    nextSample_ = first;
}

Dynamometer::~Dynamometer() = default;

void Dynamometer::start() {
    if (state_ != State::Ready) return;
    state_ = State::Initializing;
    timer_ = 4.0f;
    maxRpm_ = maxSpeed_ = maxTorque_ = maxPower_ = peakRpm_ = 0;
    shiftTimer_ = 0;
}

bool Dynamometer::takeWarning() {
    const bool w = warning_;
    warning_ = false;
    return w;
}

std::string Dynamometer::gear() const {
    const int g = vehicle_->gear();
    if (g == 0) return "R";
    if (g == 1) return "N";
    return std::to_string(g - 1);
}

void Dynamometer::step(float seconds) {
    pending_ += seconds;
    while (pending_ >= kFrame) {
        pending_ -= kFrame;
        frame();
    }
}

void Dynamometer::frame() {
    physics::Vehicle& v = *vehicle_;
    physics::VehicleControls c;
    const float rpm = v.rpm();
    switch (state_) {
        case State::Ready:
            c.brake = 1.0f;
            break;
        case State::Initializing:
            // A second of full throttle in neutral, then idle.
            c.throttle = timer_ > 3.0f ? 1.0f : 0.0f;
            v.setGear(1);
            break;
        case State::Analyzing: {
            c.throttle = 1.0f;
            // Past 97 % of the curve's top: up a gear at once the first
            // time, then after 2 s above it in each gear; 2 s in top gear
            // ends the run.
            if (rpm > 0.97f * topRpm_) {
                if (shiftTimer_ > 0.0f) shiftTimer_ -= kFrame;
                shiftTimer_ = std::clamp(shiftTimer_, 0.0f, 2.0f);
                if (shiftTimer_ == 0.0f) {
                    v.addExternalForce({0, -10000, 0}, {});
                    if (v.gear() < v.gearCount() - 1) {
                        v.setGear(v.gear() + 1);
                        shiftTimer_ = 2.0f;
                    } else {
                        state_ = State::Complete;
                        warning_ = true;
                    }
                }
            }
            break;
        }
        case State::Complete:
        case State::Done:
            // Coasting down on the brake.
            c.brake = 0.512f;
            break;
    }
    if (state_ == State::Complete && v.forwardSpeed() < 10.0f) {
        state_ = State::Done;
        warning_ = true;
    }
    v.step(kFrame, c, ground_.get());
    v.holdInPlace();
    readouts();
    // INITIALIZING's 4 s: then third gear (pressed down), ANALYZING.
    if (state_ == State::Initializing) {
        timer_ -= kFrame;
        if (timer_ < 0.0f) {
            timer_ = 0;
            v.addExternalForce({0, -10000, 0}, {});
            v.setGear(kThirdGear);
            state_ = State::Analyzing;
            warning_ = true;
            maxRpm_ = maxSpeed_ = maxTorque_ = maxPower_ = peakRpm_ = 0;
            shiftTimer_ = 0;
        }
    }
}

void Dynamometer::readouts() {
    const physics::Vehicle& v = *vehicle_;
    const float rpm = v.rpm();
    rpmShown_ = whole(rpm);
    if (rpm > maxRpm_) maxRpm_ = rpm;
    maxRpmShown_ = whole(maxRpm_);
    const float speed = std::max(v.forwardSpeed(), 0.0f) * (mph_ ? 2.235f : 3.6f);
    speedShown_ = whole(speed);
    maxSpeed_ = std::max(maxSpeed_, speed);
    maxSpeedShown_ = whole(maxSpeed_);
    if (state_ != State::Analyzing) return;
    // Torque (lb·ft or N·m) with a little noise, and power; their tops (the
    // power's rpm with its own noise).
    const int noise = (random_.next() & 3) - 2;
    float torque = std::max(v.engineTorque() * 0.29f, 0.0f);
    if (!mph_) torque *= 1.335818f;
    torque += float(noise);
    torqueShown_ = whole(torque);
    if (torque > maxTorque_) maxTorque_ = torque;
    const float power = std::max(v.engineTorque(), 0.0f) * (rpm / kRadToRpm) * kPowerFactor;
    powerShown_ = whole(power);
    if (power > maxPower_) {
        maxPower_ = power;
        peakRpm_ = rpm + float(random_.next() % 10 - 5);
    }
    // The curves: in third gear, each 74.62 rpm crossed, with ASR off.
    if (v.gear() == kThirdGear && rpm > nextSample_ && !v.asrActive()) {
        torqueSamples_.push_back(torque + float(random_.next() % 6 - 3));
        powerSamples_.push_back(power + float(random_.next() % 6 - 3));
        nextSample_ += kRpmStep;
    }
}

} // namespace game::career
