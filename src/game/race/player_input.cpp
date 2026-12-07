#include "game/race/player_input.h"

#include <algorithm>
#include <cmath>

namespace game {

physics::VehicleControls PlayerInput::update(const Raw& raw, physics::Vehicle& car, float seconds) {
    if (!car.automatic && (raw.gearUp || raw.gearDown)) {  // shifts only with manual gears
        car.setGear(car.gear() + (raw.gearUp ? 1 : -1));
    }
    const float speed = car.forwardSpeed();
    physics::VehicleControls c;
    c.brake = physics::shapeBrake(std::clamp(raw.brake, 0.0f, 1.0f));
    c.handbrake = raw.handbrake > 0.5f ? 1.0f : 0.0f;
    c.nitro = raw.nitro;
    const bool stopped = std::fabs(speed) < 1.0f;
    if (raw.throttle > 0.2f && car.gear() == 0) {
        car.setGear(2);
    } else if (raw.reverse > 0.2f && car.gear() != 0 && stopped) {
        car.setGear(0);
    }
    // HOLD BRAKE TO REVERSE: held at a standstill, BRAKE engages reverse,
    // then drives the car backwards (no longer braking) until let go.
    const bool braking = raw.brake > 0.2f;
    brakeHeld_ = brakeReverses_ && braking && stopped && car.gear() != 0 ? brakeHeld_ + seconds : 0.0f;
    if (brakeHeld_ >= kBrakeReverseHold) {
        car.setGear(0);
        brakeHeld_ = 0.0f;
        brakeReversing_ = true;
    }
    // Already in reverse (BRAKE let go and pressed again): it drives
    // backwards again, unless the car still rolls forwards (then it brakes).
    if (brakeReverses_ && braking && car.gear() == 0 && speed < 1.0f) brakeReversing_ = true;
    if (car.gear() != 0 || !braking) brakeReversing_ = false;
    float pedal = car.gear() == 0 ? raw.reverse : raw.throttle;
    if (brakeReversing_) {
        pedal = std::max(pedal, raw.brake);
        c.brake = 0.0f;
    }
    c.throttle = physics::shapeThrottle(std::clamp(pedal, 0.0f, 1.0f));

    // Steering: the stick's target shrinks with speed (to a quarter at
    // 140 mph), then the wheel turns towards it at a limited rate.
    // The response curve, on the stick's size (keys, always 0 or 1, pass unchanged).
    float stick = std::clamp(raw.steering, -1.0f, 1.0f);
    float target = 0.0f;
    if (wheel_) {
        // A wheel: linear, and the car's wheels follow it at once.
        steering_ = target = (sensitivity_ + 1.0f) * stick;
    } else {
        if (stick != 0.0f) stick = std::copysign(std::pow(std::fabs(stick), stickExponent_), stick);
        const float mph = std::min(std::fabs(speed) * 2.235f, 140.0f);
        target = speedDependent_ ? ((1.0f - mph / 140.0f) * 0.75f + 0.25f) * stick : stick;
    }
    const float change = target - steering_;
    const float rate = (stick * change <= 0.0f ? 3.0f : 1.0f) * kSteeringRate * seconds;
    steering_ += std::clamp(change, -rate, rate);
    c.steering = std::clamp(steeringFactor_ * kSensitivity * steering_, -1.0f, 1.0f);
    return c;
}

} // namespace game
