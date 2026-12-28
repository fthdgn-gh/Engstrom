#include "game/ai/ai_driver.h"

#include "game/ai/race_line_geometry.h"

#include <algorithm>
#include <cmath>

namespace game {

namespace {

constexpr float kSliding = 0.25f;         // sideways over forward speed: sliding, no line keeping
constexpr float kMaxSteering = 0.45f;     // of the lock, after SteeringFactor
constexpr float kBendHorizon = 2.0f;      // s ahead the bends are read over, plus (1 - skill)
constexpr float kAdvisoryHorizon = 6.0f;  // s, for the player's driving aid
constexpr float kAdvisorySpeed = 105.045f;
constexpr float kFinishedSpeed = 50.0f;  // m/s at most after the finish
constexpr float kFinishedBrake = 0.4f;   // past a point-to-point finish
constexpr float kStopSpacing = 17.0f;    // m: a finisher stops 17 m x (cars - its place + 1) on
constexpr float kStopBrake = 0.5f;       // ... braking so, its speed x 0.97 a step
constexpr float kStopDamping = 0.97f;
constexpr float kRollingBack = -1.0f;    // m/s: rolling backwards, stop first
constexpr float kReverseThrottle = 0.75f;
constexpr float kNearestLineTime = 4.0f;  // s of racing it takes whichever line is nearer
constexpr float kBelowLine = 1000.0f;     // cm under its line: fallen off

core::Vec3 positionOf(const physics::Vehicle& car) {
    const core::Mat4 m = car.placement();
    return {m.m[3], m.m[7], m.m[11]};
}

constexpr float kOnItsSideBrake = 0.8f;
constexpr float kRearSlide = 0.02f;  // the rear pair's lateral slip past the front pair's

// Before traffic (docs/formats/opponents.md, "Speed"): a car on its side
// brakes 0.8 off the throttle; a rear sliding more than the front lets go
// of the brake.
Traffic::Pedals tippedAndSliding(Traffic::Pedals pedals, const AiDriver::Situation& s) {
    if (s.onItsSide) pedals = {0.0f, kOnItsSideBrake};
    const float front = std::max(s.wheelLateral[0], s.wheelLateral[1]);
    const float rear = std::max(s.wheelLateral[2], s.wheelLateral[3]);
    if (rear - front > kRearSlide) pedals.brake = 0.0f;
    return pedals;
}

} // namespace

const ProgressLine& AiDriver::drivenLine(const Situation& s) const {
    const ProgressLine* l = s.lines[line()];
    return l && !l->empty() ? *l : *s.lines[Fast];
}

physics::VehicleControls AiDriver::drive(physics::Vehicle& car, const Situation& s, float seconds) {
    physics::VehicleControls c;
    c.throttle = next_.throttle * next_.throttle;
    c.brake = next_.brake * next_.brake * next_.brake;
    c.steering = std::clamp(next_.steering, -1.0f, 1.0f);
    c.handbrake = next_.handbrake;
    c.nitro = nitro_.firing();

    if (!s.lines[Fast] || !s.progress || s.lines[Fast]->empty()) return c;
    const RaceProgress& progress = *s.progress;
    const CarNearby* first = s.neighbours && !s.neighbours->empty() ? &s.neighbours->front() : nullptr;

    chooseLine(car, s, false);
    next_.handbrake = 0.0f;
    next_.steering = steering(car, s, seconds);
    const float lastThrottle = next_.throttle;
    speed(car, s, seconds);
    // Past a point-to-point finish the car brakes (speed()), then, once it is
    // 17 m x (cars - its place + 1) on, brakes harder and its speed falls
    // 3 % a step: the finishers stop in a line (docs/formats/opponents.md).
    if (progress.finished() && drivenLine(s).pointToPoint()) {
        sinceFinish_ += car.localVelocity().z * seconds;
        if (sinceFinish_ > kStopSpacing * float(s.carCount - s.place + 1)) {
            next_.throttle = 0.0f;
            next_.brake = kStopBrake;
            car.scaleLocalVelocity({kStopDamping, 1.0f, kStopDamping});
        }
    } else {
        sinceFinish_ = 0.0f;
    }

    NitroPolicy::Input n;
    n.extremeNitro = s.extremeNitro;
    n.finished = progress.finished();
    n.sprint = s.sprint;
    n.named = named;
    n.bend = bend_;
    n.lastThrottle = lastThrottle;
    n.averageSlide = s.averageSlide;
    n.raceLaps = s.raceLaps;
    n.laps = progress.laps();
    n.attackLine = line() == Attack;
    n.first = first;
    n.mode = mode();
    nitro_.update(car, n, dice_, seconds);

    // The player's own car drives at skill 1: no mode, rubber band or
    // mistakes (docs/formats/opponents.md, "Skill and the rubber band").
    if (s.player) {
        pace_.setFull();
        return c;
    }
    // The driver's mode, from the nearest cars ahead and behind on the lap.
    if (!modeStarted_) {
        mode_.start(named, dice_);
        modeStarted_ = true;
    }
    DriverMode::Input d;
    d.named = named;
    d.aggression = aggression;
    if (s.neighbours) {
        const CarNearby* behind = nullptr;
        for (const CarNearby& n : *s.neighbours) {
            const float m = std::fabs(n.gap) * 0.01f;
            float& nearest = n.gap > 0.0f ? d.gapAhead : d.gapBehind;
            if (nearest < 0.0f || m < nearest) nearest = m;
            if (n.gap <= 0.0f && (!behind || n.gap > behind->gap)) behind = &n;
        }
        d.teammateBehind = behind && behind->teammate && behind->gap > -1000.0f;
    }
    d.place = s.place;
    d.playerPlace = s.playerPlace;
    d.speed = std::sqrt(core::dot(car.velocity(), car.velocity()));
    d.sprint = s.sprint;
    d.finished = progress.finished();
    mode_.update(d, seconds);

    Pace::Input p;
    p.baseSkill = baseSkill;
    p.skillBonus = skillBonus;
    p.named = named;
    p.raceTime = progress.raceTime();
    p.place = s.place;
    p.playerPlace = s.playerPlace;
    p.aiLevel = s.aiLevel;
    p.aiLevelThrottle = s.aiLevelThrottle;
    p.hard = s.hard;
    p.rivals = s.rivals;
    p.mode = mode_.mode();
    p.cars = s.neighbours;
    pace_.update(p, dice_, seconds, next_.throttle);

    Mistakes::Input m;
    const core::Vec3 v = car.velocity();
    m.speed = std::sqrt(core::dot(v, v));
    m.forward = car.forwardSpeed();
    m.named = named;
    m.place = s.place;
    m.playerPlace = s.playerPlace;
    m.hard = s.hard;
    m.often = s.rivals.mistakes;
    m.every = mode_.mistakeInterval();
    m.forced = mode_.exhausted(named);
    const Mistakes::Began began = mistakes_.update(next_, m, dice_, seconds);
    if (began != Mistakes::Began::None) mode_.afterMistake(named, began == Mistakes::Began::Spin);
    spun_ = mistakes_.spunOut() || std::fabs(headingError_) > 2.1991f;
    return c;
}

void AiDriver::watchBehind(const Situation& s, float seconds) {
    // Falls from the start only (clamped before this step's rise); the
    // nearest car behind, of another crew, within 10 m makes it rise.
    if (s.racing) tailgated_ = std::clamp(tailgated_ - seconds, 0.0f, 10.0f);
    const CarNearby* behind = nullptr;
    if (s.neighbours) {
        for (const CarNearby& n : *s.neighbours) {
            if (n.gap < 0.0f && (!behind || n.gap > behind->gap)) behind = &n;
        }
    }
    if (behind && !behind->teammate && behind->gap > -1000.0f) tailgated_ += 2.0f * seconds;
}

float AiDriver::steering(physics::Vehicle& car, const Situation& s, float seconds) {
    const LinePlace place = LinePlace::of(drivenLine(s), *s.progress);
    const core::Mat4 m = car.placement();
    const core::Vec3 position{m.m[3], m.m[7], m.m[11]};
    const core::Vec3 heading = horizontal({m.m[2], m.m[6], m.m[10]});
    const float forward = car.forwardSpeed();
    const float sideways = std::fabs(core::dot(car.velocity(), core::normalize({m.m[0], m.m[4], m.m[8]})));

    // Turn onto the line's direction a speed-dependent distance ahead.
    float angle = headingError(heading, directionAhead(place, lookAhead(forward)));
    headingError_ = angle;

    // Unless sliding: back onto the line, and round the cars about.
    if (sideways < kSliding * std::fabs(forward)) {
        LineKeeper::Input in;
        in.angle = angle;
        in.forward = forward;
        in.bend = bend_;
        in.raceTime = s.progress->raceTime();
        angle += keeper_.correct(car, offsetFrom(place, position), in, seconds);
        if (s.neighbours && !recovery_.reversing()) angle = traffic_.steerAround(angle, *s.neighbours, s.sprint);
    }

    const float shaped = recovery_.steerOut(steeringShape(angle), seconds);
    return std::clamp(std::clamp(shaped, -1.0f, 1.0f) * steeringFactor_, -kMaxSteering, kMaxSteering);
}

void AiDriver::speed(const physics::Vehicle& car, const Situation& s, float seconds) {
    next_.throttle = next_.brake = 0.0f;
    if (!s.racing) return;  // held on the grid by the race
    const RaceProgress& progress = *s.progress;
    const ProgressLine& line = drivenLine(s);

    bend_ = bendMeasure(LinePlace::of(line, progress), car.velocity(), (1.0f - pace_.skill()) + kBendHorizon);
    float target = cornerSpeed(bend_, pace_.skill(), s.minCornerSpeed);
    if (bend_ >= 0.2f) target *= cornering;  // the car's class (no limit on a straight)
    if (progress.finished()) target = std::clamp(target, 0.0f, kFinishedSpeed);

    const float forward = car.forwardSpeed();
    const SpeedControl control = speedControl(forward, target);
    Traffic::Pedals pedals{control.throttle, control.brake};
    if (forward < kRollingBack && !recovery_.reversing()) pedals = {0.0f, 1.0f};
    pedals = tippedAndSliding(pedals, s);

    Traffic::Road road;
    road.speed = forward;
    road.bend = bend_;
    road.raceTime = progress.raceTime();
    road.lineOffset = keeper_.lastOffset();
    road.touchingCars = car.bodyContacts().withCars > 0;
    road.sprint = s.sprint;
    traffic_.yield(pedals, s.neighbours, road, seconds);

    if (recovery_.reversing()) pedals.throttle = kReverseThrottle;
    if (progress.finished() && line.pointToPoint()) pedals = {0.0f, kFinishedBrake};  // slow down and stop
    next_.throttle = pedals.throttle;
    next_.brake = pedals.brake;
}

void AiDriver::chooseLine(const physics::Vehicle& car, const Situation& s, bool player) {
    if (!s.lines[Fast] || !s.lines[Attack] || s.lines[Attack]->empty() || !s.progress) return;
    bool changed;
    if (s.progress->raceTime() < kNearestLineTime || player) {
        changed = lineChoice_.takeNearest(s.lines, *s.progress, positionOf(car));
    } else {
        changed = lineChoice_.pass(s.neighbours && !s.neighbours->empty() ? &s.neighbours->front() : nullptr);
    }
    if (changed) keeper_.restartPull();
}

bool AiDriver::tick(const physics::Vehicle& car, const Situation& s, float seconds) {
    lineChoice_.elapse(seconds);
    traffic_.elapse(seconds);
    if (!s.progress || !s.racing) return false;
    bool belowLine = false;
    if (!s.progress->finished()) {
        const float lineHeight = drivenLine(s).points()[size_t(s.progress->next())].position.y;
        belowLine = positionOf(car).y < lineHeight - kBelowLine;
    }
    return recovery_.update(car, s.progress->raceDistance(), s.done, belowLine, s.contactTick, s.knocked, seconds);
}

float AiDriver::advisorySpeed(const physics::Vehicle& car, const Situation& s) const {
    const float bend = bendMeasure(LinePlace::of(drivenLine(s), *s.progress), car.velocity(), kAdvisoryHorizon);
    return std::max((1.0f - bend) * kAdvisorySpeed, s.minCornerSpeed);
}

} // namespace game
