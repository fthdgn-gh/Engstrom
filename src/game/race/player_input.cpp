#include "game/race/player_input.h"

#include <algorithm>
#include <cmath>

namespace game {

physics::VehicleControls PlayerInput::update(const Raw& raw, physics::Vehicle& car, float seconds) {
    if (!car.automatic && (raw.gearUp || raw.gearDown)) {  // shifts only with manual gears
        car.setGear(car.gear() + (raw.gearUp ? 1 : -1));
    }
    const float speed = car.forwardSpeed();
    // Each pedal counts only past the dead zone: the throttle squared, the
    // brake cubed, the handbrake on or off.
    const auto pressed = [](float v) { return v > kDeadZone ? std::min(v, 1.0f) : 0.0f; };
    physics::VehicleControls c;
    c.brake = physics::shapeBrake(pressed(raw.brake));
    c.handbrake = raw.handbrake > kDeadZone ? 1.0f : 0.0f;
    c.nitro = raw.nitro;
    float pedal = pressed(raw.throttle);
    if (car.automatic) {
        // REVERSE takes reverse at any speed and is the throttle; THROTTLE
        // takes first gear from reverse or neutral, or neutral when standing
        // on the brake (the engine revs on the line).
        if (raw.reverse > kDeadZone) {
            car.setGear(0);
            pedal = pressed(raw.reverse);
        } else if (pedal > 0.0f) {
            if (std::fabs(speed) < 0.1f && c.brake > 0.9f) {
                car.setGear(1);
            } else if (car.gear() < 2) {
                car.setGear(2);
            }
        }
    }
    const bool stopped = std::fabs(speed) < 1.0f;
    // HOLD BRAKE TO REVERSE: held at a standstill, BRAKE engages reverse,
    // then drives the car backwards (no longer braking) until let go.
    // Not with THROTTLE held too: the gas and the brake at a standstill are
    // the launch rev (neutral) or a burnout. THROTTLE leaves reverse again
    // with manual gears too.
    const bool braking = raw.brake > kDeadZone, gas = pressed(raw.throttle) > 0.0f;
    if (brakeReverses_ && !car.automatic && gas && !braking && car.gear() == 0) car.setGear(2);
    brakeHeld_ = brakeReverses_ && braking && !gas && stopped && car.gear() != 0 ? brakeHeld_ + seconds : 0.0f;
    if (brakeHeld_ >= kBrakeReverseHold) {
        car.setGear(0);
        brakeHeld_ = 0.0f;
        brakeReversing_ = true;
    }
    // Already in reverse (BRAKE let go and pressed again): it drives
    // backwards again, unless the car still rolls forwards (then it brakes).
    if (brakeReverses_ && braking && car.gear() == 0 && speed < 1.0f) brakeReversing_ = true;
    if (car.gear() != 0 || !braking) brakeReversing_ = false;
    if (brakeReversing_) {
        pedal = std::max(pedal, pressed(raw.brake));
        c.brake = 0.0f;
    }
    c.throttle = physics::shapeThrottle(pedal);

    // Steering: the stick through its response curve (keys, always 0 or 1,
    // pass unchanged), its target shrunk with speed (to a quarter at 140
    // mph), then the wheel turns towards it at a limited rate.
    const float stick = std::clamp(raw.steering, -1.0f, 1.0f);
    const auto curve = [&](float exponent) {
        if (stick == 0.0f) return 0.0f;
        return std::clamp(std::copysign(std::pow(std::fabs(stick), exponent), stick), -1.0f, 1.0f);
    };
    float target = 0.0f;
    if (wheel_ && multiTurn_) {
        target = std::clamp((sensitivity_ + 1.0f) * stick, -1.0f, 1.0f);
    } else {
        target = curve(wheel_ ? wheelExponent(sensitivity_) : padExponent(sensitivity_));
        if (!wheel_ || speedDependent_) {
            const float mph = std::min(std::fabs(speed) * 2.235f, 140.0f);
            target *= (1.0f - mph / 140.0f) * 0.75f + 0.25f;
        }
    }
    // A wheel is followed at once; a pad's turn moves 0.61 a second, three
    // times that when the stick does not pull the way it moves.
    const float change = target - steering_;
    const float rate = (wheel_ ? kWheelRate : (stick * change <= 0.0f ? 3.0f : 1.0f) * kSteeringRate) * seconds;
    steering_ += std::clamp(change, -rate, rate);
    // Past the target's side (the stick thrown the other way) it drops to
    // straight at once.
    if (target * steering_ < 0.0f) steering_ = 0.0f;
    c.steering = std::clamp(steeringFactor_ * kSensitivity * steering_, -1.0f, 1.0f);
    return c;
}

} // namespace game
