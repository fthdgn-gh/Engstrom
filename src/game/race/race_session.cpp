#include "game/race/race_session.h"

#include "game/race/car_value.h"

#include "core/text.h"
#include "game/ai/ai_controls.h"
#include "game/ai/race_line_geometry.h"
#include "game/race/race_car.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace game {

namespace {

// An eliminated opponent stays in sight this long, then waits at this height (cm).
constexpr float kOutShown = 3.0f, kOutDepth = -50000.0f;

core::Vec3 positionOf(const physics::Vehicle& v) {
    const core::Mat4 m = v.placement();
    return {m.m[3], m.m[7], m.m[11]};
}

// The ground's height under (x, z) near `y`, or `y` if there is none.
constexpr float kNothingBelow = 20000.0f;  // cm: no ground this far under a car is none

float groundAt(const physics::CollisionMesh* ground, float x, float z, float y) {
    float h = y;
    if (ground) ground->groundHeight(x, z, y + 300.0f, h);
    return h;
}

} // namespace

RaceSession::RaceSession(const assets::RouteSpline& route, const physics::CollisionMesh* ground, int laps,
                         float countdown)
    : line_(route, "FAST"), grid_(route.grid), ground_(ground), laps_(std::max(1, laps)), clock_(-countdown) {
    if (countdown <= 0.0f) phase_ = Phase::Racing;
    // The race code's lines: FAST (0; distances count on it), ATTACK (1),
    // CENTRE (2), numbered as the route file's splines. A point-to-point route
    // is one run to its finish, whatever the race's laps (as the game sets the race up).
    const bool toFinish = route.pointToPointFinish > 0;
    const char* names[3] = {"FAST", "ATTACK", "CENTRE"};
    for (int l = 0; l < 3; ++l) {
        auto spline = route.splines.find(names[l]);
        if (spline == route.splines.end() && l == 0) spline = route.splines.begin();
        if (spline != route.splines.end())
            progressLines_[l] = ProgressLine(spline->second, toFinish ? route.pointToPointFinish : -1);
    }
    const ProgressLine& fast = progressLines_[0];
    bends_ = findBends(fast);
    if (toFinish) {
        laps_ = 1;
        finish_ = fast.empty() ? 0.0f : fast.points()[size_t(route.pointToPointFinish)].distance;
    } else {
        finish_ = fast.lapLength() * float(laps_);
    }
}

int RaceSession::addCar(const std::string& name, const assets::CarDynamics& dynamics, bool player,
                        physics::VehicleShapes shapes, float skill, bool named,
                        const physics::VehicleUpgrades& upgrades, const FittedParts& parts) {
    Car car;
    car.name = name;
    car.player = player;
    if (player) car.seat = seats();  // the next player
    car.vehicle = std::make_unique<physics::Vehicle>(dynamics, upgrades, std::move(shapes));
    tuneCarForRace(*car.vehicle, player, carCornering(name, dynamics));
    car.topTorqueRpm = dynamics.torqueCurveRpm.empty() ? 0.0f : dynamics.torqueCurveRpm.back();
    car.bhp = carBhp(dynamics, upgrades.turbo);
    car.parts = parts;
    car.effects = CarEffects(uint32_t(cars_.size() + 1) * 40503u);
    // Unworn, writing from these dynamics (game::addRaceEntry gives the bases
    // from before the parts).
    car.wear = CarWear(CarWear::bases(dynamics, dynamics), 0.0f, 0.0f);
    car.offroad = OffroadDrag(uint32_t(cars_.size() + 1) * 69069u);
    car.ai = AiDriver(dynamics.steeringFactor, uint32_t(cars_.size() + 1) * 2654435761u);
    car.ai.baseSkill = skill;
    car.ai.named = named;
    const size_t slot = cars_.size();
    placeAt(car, slot);  // until placeOnGrid: the next point
    cars_.push_back(std::move(car));
    return int(slot);
}

void RaceSession::placeAt(Car& car, size_t point) {
    core::Vec3 p{0, 0, 0};
    float heading = 0.0f;
    if (point < grid_.size()) {
        p = {grid_[point].position[0], grid_[point].position[1], grid_[point].position[2]};
        heading = grid_[point].heading;
    } else if (!line_.empty()) {  // more cars than grid points: queue behind along the line
        const float back = -800.0f * float(point - grid_.size() + 1);
        p = line_.pointAt(back);
        const core::Vec3 d = line_.directionAt(back);
        heading = std::atan2(d.x, d.z);
    }
    car.vehicle->place({p.x, groundAt(ground_, p.x, p.z, p.y) + 5.0f, p.z}, heading);
    car.progress.reset(line_, positionOf(*car.vehicle), {std::sin(heading), 0.0f, std::cos(heading)});
    car.lastPlacement = car.vehicle->placement();
}

void RaceSession::placeOnGrid(int heat) {
    const size_t n = cars_.size();
    for (size_t i = 0; i < n; ++i) {
        // The arcade puts the first car at the back; a career race car i on
        // point i (docs/formats/career.md, "The grid").
        size_t point = careerGrid_ ? i : n - 1 - i;
        if (sprint_) point = (point + size_t(std::max(heat, 0))) % n;
        placeAt(cars_[i], point);
    }
}

int RaceSession::playerIndex() const {
    return seatIndex(0);
}

int RaceSession::seatIndex(int seat) const {
    for (size_t i = 0; i < cars_.size(); ++i) {
        if (cars_[i].player && cars_[i].seat == seat) return int(i);
    }
    return -1;
}

int RaceSession::seats() const {
    int n = 0;
    for (const Car& car : cars_) n += car.player ? 1 : 0;
    return n;
}

void RaceSession::seatSteps() {
    // The other players (split screen), as playerStep does player 1's:
    // their gearbox as their own AUTO-GEARS says (a sprint manual only; the
    // AI's automatic once finished), their reset, their controls quantized
    // as a recording keeps them; a replay's instead. (Run after playerStep:
    // this step is stepIndex_ - 1.)
    if (autopilot_) return;  // the AI drives every car
    const size_t index = stepIndex_ - 1;
    for (int seat = 1; seat < kSeats; ++seat) {
        const int i = seatIndex(seat);
        if (i < 0) continue;
        Car& car = cars_[size_t(i)];
        ReplayStep s;
        if (playing_) {
            if (index < playing_->secondSteps.size()) {
                s = playing_->secondSteps[index];
            } else {  // past the end: no input
                s.gear = int8_t(car.vehicle->gear());
                if (car.vehicle->automatic) s.flags |= ReplayStep::kAutomatic;
            }
            if (s.flags & ReplayStep::kRecover) recover(i);
            car.vehicle->automatic = (s.flags & ReplayStep::kAutomatic) != 0;
            car.vehicle->setGear(s.gear);
        } else {
            car.vehicle->automatic = (seatAutoGears_[size_t(seat)] && !sprint_) || car.finished;
            s = ReplayStep::from(seatControls_[size_t(seat)]);
            if (recoverRequested_[size_t(seat)]) {
                s.flags |= ReplayStep::kRecover;
                recover(i);
            }
            s.gear = int8_t(car.vehicle->gear());
            if (car.vehicle->automatic) s.flags |= ReplayStep::kAutomatic;
            if (recording_ && seat == 1) recording_->secondSteps.push_back(s);
        }
        recoverRequested_[size_t(seat)] = false;
        seatControls_[size_t(seat)] = s.controls();
    }
}

void RaceSession::update(float seconds, const physics::VehicleControls& playerControls) {
    playerControls_ = playerControls;
    accumulator_ = std::min(accumulator_ + seconds, 0.25f);
    while (accumulator_ >= kStep) {
        for (Car& car : cars_) {
            car.lastPlacement = car.vehicle->placement();
            for (int w = 0; w < car.vehicle->wheelCount() && w < 4; ++w) {
                car.lastLift[size_t(w)] = car.vehicle->wheelInfo(w).lift;
                car.lastSteer[size_t(w)] = car.vehicle->wheelInfo(w).steer;
            }
        }
        step();
        accumulator_ -= kStep;
    }
}

core::Mat4 RaceSession::drawnPlacement(int i) const {
    const Car& car = cars_[size_t(i)];
    const core::Mat4 now = car.vehicle->placement();
    // Not across a jump (put back on the road): 10 m in a step is 600 m/s.
    const core::Vec3 moved = {now.m[3] - car.lastPlacement.m[3], now.m[7] - car.lastPlacement.m[7],
                              now.m[11] - car.lastPlacement.m[11]};
    if (core::dot(moved, moved) > 1000.0f * 1000.0f) return now;
    return core::blendPlacement(car.lastPlacement, now, stepBlend());
}

float RaceSession::drawnLift(int i, int wheel) const {
    const Car& car = cars_[size_t(i)];
    const float now = car.vehicle->wheelInfo(wheel).lift;
    return car.lastLift[size_t(wheel)] + (now - car.lastLift[size_t(wheel)]) * stepBlend();
}

float RaceSession::drawnSteer(int i, int wheel) const {
    const Car& car = cars_[size_t(i)];
    const float now = car.vehicle->wheelInfo(wheel).steer;
    return car.lastSteer[size_t(wheel)] + (now - car.lastSteer[size_t(wheel)]) * stepBlend();
}

void RaceSession::playerStep() {
    const int player = playerIndex();
    if (player < 0) {
        // No player car (a watched career race): the clock still counts the
        // step, and a recording keeps its count.
        if (recording_) recording_->steps.push_back(ReplayStep{});
        ++stepIndex_;
        return;
    }
    physics::Vehicle& car = *cars_[size_t(player)].vehicle;
    ReplayStep s;
    if (autopilot_) {
        // The AI drives it (step()): nothing to feed, nothing to put back on
        // the line; a recording keeps the count of steps and the flag.
        recoverRequested_[0] = false;
        playerControls_ = s.controls();  // none (the grid's revving included)
        if (playing_ && stepIndex_ < playing_->steps.size()) {
            hardAi_ = (playing_->steps[stepIndex_].flags & ReplayStep::kHardAi) != 0;
        }
        if (hardAi_) s.flags |= ReplayStep::kHardAi;
        if (recording_) {
            recording_->autopilot = true;
            recording_->steps.push_back(s);
        }
        ++stepIndex_;
        return;
    }
    if (playing_) {
        if (stepIndex_ < playing_->steps.size()) {
            s = playing_->steps[stepIndex_];
        } else {  // past the end: no input
            s.gear = int8_t(car.gear());
            if (car.automatic) s.flags |= ReplayStep::kAutomatic;
        }
        if (s.flags & ReplayStep::kRecover) recover(player);
        car.automatic = (s.flags & ReplayStep::kAutomatic) != 0;
        hardAi_ = (s.flags & ReplayStep::kHardAi) != 0;
        car.setGear(s.gear);
    } else {
        // Live: the controls quantized as a recording stores them, so a
        // replay feeds the car exactly what this run did. The gearbox as
        // AUTO-GEARS says, but a sprint is manual gears only (english 73
        // "Manual gears only in sprint mode"). Past the finish the AI drives
        // it with the automatic its own cars have (a choice: whether the
        // game's option still holds then is not decoded), as on autopilot.
        car.automatic = (autoGears_ && !sprint_) || cars_[size_t(player)].finished || autopilot_;
        s = ReplayStep::from(playerControls_);
        if (recoverRequested_[0]) {
            s.flags |= ReplayStep::kRecover;
            recover(player);
        }
        s.gear = int8_t(car.gear());
        if (car.automatic) s.flags |= ReplayStep::kAutomatic;
        if (hardAi_) s.flags |= ReplayStep::kHardAi;
        if (recording_) recording_->steps.push_back(s);
    }
    recoverRequested_[0] = false;
    playerControls_ = s.controls();
    ++stepIndex_;
}

void RaceSession::slipstreams() {
    // Slipstreams, every car before the physics moves any: a car within 447 cm
    // of the point 600 cm behind another (along that car's velocity) has its
    // drag cut by |v|^2 x 7e-5 of the other's speed, by half at most. The
    // first such car in the race's order counts.
    constexpr float kBehind = 600.0f, kReach = 447.0f, kPerSpeedSq = 7e-5f, kMaxCut = 0.5f;
    for (Car& car : cars_) {
        float factor = 1.0f;
        car.slipstreamOf = -1;
        const core::Vec3 me = car.vehicle->centre();
        for (const Car& other : cars_) {
            if (&other == &car) continue;
            const core::Vec3 v = other.vehicle->velocity();
            const float speedSq = core::dot(v, v);
            if (speedSq <= 0.0f) continue;  // the game divides by the speed: never in reach
            const core::Vec3 d = other.vehicle->centre() - v * (kBehind / std::sqrt(speedSq)) - me;
            if (core::dot(d, d) >= kReach * kReach) continue;
            factor = 1.0f - std::clamp(speedSq * kPerSpeedSq, 0.0f, kMaxCut);
            car.slipstreamOf = int(&other - cars_.data());
            car.slipstreamDistance = std::sqrt(core::dot(d, d)) / kReach;
            break;
        }
        car.vehicle->setSlipstream(factor);
    }
}

void RaceSession::refillNitrous(physics::Vehicle& vehicle, bool firing) {
    nitrousRest_ = firing ? 0.0f : nitrousRest_ + kStep;
    const float tank = vehicle.upgrades().nitroAmount;
    if (tank <= 0.0f || nitrousRest_ < nitrousWait_ || vehicle.nitroLeft() >= tank) return;
    vehicle.setNitroLeft(std::min(vehicle.nitroLeft() + tank * kStep / nitrousFill_, tank));
}

void RaceSession::step() {
    ++ticks_;
    clock_ += kStep;
    if (phase_ == Phase::Countdown && clock_ >= 0.0f) {
        phase_ = Phase::Racing;
        for (Car& car : cars_) car.startDistance = car.race.distanceFromStart();
    }
    playerStep();
    seatSteps();

    // On the grid every car waits in neutral: the engine revs, the car stays.
    // First gear goes in at the start. (A stand-in: how the game holds cars
    // at the start is not decoded.)
    for (Car& car : cars_) {
        physics::Vehicle& v = *car.vehicle;
        if (phase_ == Phase::Countdown) {
            v.setGear(1);
        } else if (!launched_ && v.gear() == 1) {
            v.setGear(2);
        }
    }
    if (phase_ == Phase::Racing) launched_ = true;

    resetCooldown_ = std::max(0.0f, resetCooldown_ - kStep);
    slipstreams();

    // Each car steps in turn against the others as they are (as the game
    // does): a collision impulse also pushes the car it hits.
    std::vector<physics::Vehicle*> vehicles;
    for (Car& car : cars_) {
        if (!car.out) vehicles.push_back(car.vehicle.get());
    }

    for (Car& car : cars_) {
        if (car.out) {
            car.outFor += kStep;
            if (!car.player && car.outFor > kOutShown) {
                // Gone: far below the world, where nothing sees, hears or
                // meets it, and not driven any more.
                if (car.outFor <= kOutShown + kStep) {
                    const core::Vec3 p = positionOf(*car.vehicle);
                    car.vehicle->place({p.x, kOutDepth, p.z}, 0.0f);
                    car.lastPlacement = car.vehicle->placement();
                }
                continue;
            }
        }
        const int index = int(&car - cars_.data());
        const std::vector<AiDriver::Neighbour> around = neighbours(index);
        AiDriver::Situation s;
        s.lines[AiDriver::Fast] = &progressLines_[0];
        s.lines[AiDriver::Attack] = &progressLines_[1];
        s.progress = &car.race;
        s.neighbours = &around;
        s.racing = phase_ != Phase::Countdown;
        s.contactTick = contactTick();
        s.sprint = sprint_;
        s.place = car.place;
        s.player = car.player;
        const int player = playerIndex();
        s.playerPlace = player >= 0 ? cars_[size_t(player)].place : 0;
        s.aiLevel = aiLevel_;
        s.aiLevelThrottle = aiLevelThrottle_;
        s.hard = hardAi_;
        if (player >= 0 && car.mate == 0) s.rivals = rivals_;
        s.done = car.finished && progressLines_[0].pointToPoint();
        s.averageSlide = car.effects.averageSlide();
        for (size_t w = 0; w < 4; ++w) s.wheelLateral[w] = car.effects.wheels()[w].lateral;
        s.onItsSide = car.effects.onItsSide();
        s.raceLaps = laps_;
        s.extremeNitro = extremeNitro_;
        s.carCount = int(cars_.size());

        if (!car.player) car.ai.watchBehind(s, kStep);
        physics::VehicleControls c;
        // A player's: theirs, live (player 1's) or set (the others').
        const physics::VehicleControls& mine = car.seat > 0 ? seatControls_[size_t(car.seat)] : playerControls_;
        if (car.player) {
            car.ai.chooseLine(*car.vehicle, s, true);  // its line still shapes its progress
            advisorySpeed_[size_t(car.seat)] = car.ai.advisorySpeed(*car.vehicle, s);
            cornerWarning_[size_t(car.seat)].update(bends_, progressLines_[0], car.race.next(), car.race.lapDistance(),
                                                    car.vehicle->forwardSpeed());
        }
        if (phase_ == Phase::Countdown) {
            // On the grid (docs/formats/opponents.md, "The grid"): every car
            // on its handbrake, its motion pinned after each step (below), in
            // neutral (the game's AI sits in first with the clutch open: the
            // same for the engine). The AI blips its engine and brakes only
            // once it has crept; the player's pedals count from 10 s before
            // the go (before that the AI's blips drive its car too), no nitro.
            const float left = -clock_;
            c.handbrake = 1.0f;
            if (car.player && left < 10.0f) {
                c.throttle = mine.throttle;
                c.brake = mine.brake;
                c.steering = mine.steering;
            } else if (car.remote) {
                // Another machine's car waits on its handbrake alone.
            } else {
                c.throttle = car.ai.gridThrottle(left, kStep);
                c.brake = car.gridCrept ? 1.0f : 0.0f;
            }
        } else if (car.player && !car.finished && !autopilot_) {
            c = mine;
            // NITRO fires only with a nitro fitted, the throttle past 0.9
            // (squared), off the brake, in a forward gear. An Extreme Nitrous
            // race keeps the tank full and fires it so without NITRO.
            physics::Vehicle& v = *car.vehicle;
            if (extremeNitro_) {
                v.setNitroLeft(15.0f);
                c.nitro = true;
            }
            c.nitro =
                c.nitro && v.upgrades().nitroAmount > 0.0f && c.throttle > 0.9f && c.brake == 0.0f && v.gear() >= 2;
            if (nitrousFill_ > 0.0f) refillNitrous(v, c.nitro && v.nitroLeft() > 0.0f);
        } else if (car.remote) {
            int gear = car.vehicle->gear();
            if (!car.remote->drive(c, gear, car.horn)) c.handbrake = 1.0f;
            if (gear != car.vehicle->gear()) car.vehicle->setGear(gear);
        } else {
            // The AI drives the rest, and the player's car once it has
            // finished (the game then ignores its input; at most 50 m/s, no
            // nitro).
            c = car.ai.drive(*car.vehicle, s, kStep);
            if (car.player && autopilot_ && !car.finished && autopilotNitroFrom_ >= 0.0f) {
                const float left = (raceDistance() - car.race.distanceFromStart()) / 100.0f;
                c.nitro = left <= autopilotNitroFrom_ && car.vehicle->upgrades().nitroAmount > 0.0f &&
                          c.throttle > 0.9f && c.brake == 0.0f && car.vehicle->gear() >= 2;
            }
            car.horn = car.ai.horn(kStep);
            if (car.out) {  // it pulls up
                c.throttle = 0.0f;
                c.brake = 0.5f;
                c.nitro = car.horn = false;
            }
            // Reverse while backing out, else first gear from reverse or
            // neutral, as the game shifts for the AI.
            physics::Vehicle& v = *car.vehicle;
            if (car.ai.reversing()) {
                if (v.gear() != 0) v.setGear(0);
            } else if (v.gear() < 2) {
                v.setGear(2);
            }
        }
        // A replay file's car: its key's controls (docs/formats/replays.md).
        ReplayKey key;
        const bool keyed = keys_ && sampleReplay(*keys_, size_t(index), keyTime(), key);
        if (keyed) {
            c = {};
            c.throttle = key.throttle;
            c.brake = key.brake ? 0.5f : 0.0f;
            c.steering = key.steering;
            c.nitro = key.nitro;
            car.horn = false;  // the demo's horns stay silent
            if (car.vehicle->gear() != key.gear) car.vehicle->setGear(key.gear);
        }
        // The damage's failures (docs/formats/damage.md, "What fails"): the
        // pull, the leak, the blown turbo. A human at the wheel: the player's
        // car until it finishes (then the AI drives it).
        const bool human = car.player && !car.finished && !autopilot_;
        {
            physics::Vehicle& v = *car.vehicle;
            float nitro = v.nitroLeft(), turbo = v.upgrades().turbo;
            const bool hasTurbo = turbo != 1.0f, hasNitro = v.upgrades().nitroAmount > 0.0f;
            car.damage.update(c.steering, nitro, turbo, hasTurbo, hasNitro, human);
            if (nitro != v.nitroLeft()) v.setNitroLeft(nitro);
            if (turbo != v.upgrades().turbo) v.setTurbo(turbo);
        }
        car.offroad.apply(*car.vehicle, kStep, wet_);
        car.controls = c;
        static const std::vector<physics::Vehicle*> kNone;
        car.vehicle->step(kStep, c, ground_, carsCollide_ && !car.out ? vehicles : kNone);
        if (phase_ == Phase::Countdown) {
            // Held still: the game sets each car's velocity to (0, 0.001, 0)
            // m/s in its frame after every step, its turning kept.
            car.gridCrept = car.gridCrept || std::fabs(car.vehicle->forwardSpeed()) > 0.01f;
            car.vehicle->setLocalVelocity({0.0f, 0.001f, 0.0f});
        }
        car.vehicle->limitTilt();  // the racer's frame update, after the step
        // The fastest it has gone, in mph (the online lap boards').
        const core::Vec3 v = car.vehicle->velocity();
        car.topSpeed = std::max(car.topSpeed, std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z) * 2.235f);
        car.vehicle->scrape(kStep);
        if (car.remote && phase_ != Phase::Countdown) car.remote->pull(*car.vehicle);
        if (!keyed && !car.remote) {
            // Under two wheels down for 4 s: any car, the player's too, is
            // put back on the track (docs/formats/opponents.md, "Recovery").
            int down = 0;
            for (int w = 0; w < car.vehicle->wheelCount(); ++w) down += car.vehicle->wheelInfo(w).contact ? 1 : 0;
            car.fewWheelsTime = down < 2 ? car.fewWheelsTime + kStep : 0.0f;
            if (car.fewWheelsTime > 4.0f) {
                car.fewWheelsTime = 0;
                recover(index);
            }
        }
        if (keyed) {
            car.vehicle->pullTo(key.position, key.qx, key.qy, key.qz, key.qw, 0.7f);
            car.vehicle->setSpins(key.wheelSpin, key.rpm);
        }
        car.effects.update(*car.vehicle, kStep, car.player, contactTick());
        if (!keys_) knock(car, human, contactTick());  // (whether a replay's cars take damage is open)
        // The brakes do not wear on the grid: the port holds every car there
        // on its brake, where the game's AI holds its handbrake.
        car.wear.step(*car.vehicle, car.effects, car.crash, kStep, showOffMinutes_ > 0.0f,
                      !testDrive_ && phase_ != Phase::Countdown);
        if (car.player) padStep(car, human);
        car.progress.update(line_, positionOf(*car.vehicle));

        // The game's count (docs/formats/game-modes.md, "Race progress"): laps
        // over the start, the finish; its clock runs from the start.
        const ProgressLine& driven = progressLines_[car.ai.line()];
        const float clock = phase_ != Phase::Countdown ? kStep : 0.0f;
        if (roads_.empty() &&
            car.race.update(progressLines_[0], driven.empty() ? progressLines_[0] : driven, positionOf(*car.vehicle),
                            laps_, clock) &&
            !car.finished && !car.remote && showOffMinutes_ <= 0.0f) {
            const float mph = car.vehicle->forwardSpeed() * kSpeedToMph;
            if (car.player && car.seat == 0) lineSpeed_ = mph;
            const bool slow = car.player && challenge_ == Challenge::FinishSpeed && mph < challengeTarget_;
            finishCar(car, slow ? SpeedNotReached : Completed);
        }
        // Facing away from the line ahead (the AI's look: docs/formats/game-modes.md,
        // "Race progress"): the HUD's WRONG WAY, only once the race is on.
        if (phase_ != Phase::Countdown && roads_.empty()) {
            const LinePlace place = LinePlace::of(driven.empty() ? progressLines_[0] : driven, car.race);
            const core::Mat4 m = car.vehicle->placement();
            const core::Vec3 heading = horizontal({m.m[2], m.m[6], m.m[10]});
            const core::Vec3 ahead = directionAhead(place, lookAhead(car.vehicle->forwardSpeed()));
            car.race.watchHeading(core::dot(heading, ahead) < 0.3f, kStep);
        }
        if (car.player && showOffMinutes_ > 0.0f) showOffStep(car, c);
        if (car.player && !car.finished && phase_ != Phase::Countdown) challengeStep(car);
        if (!car.finished) car.lap = car.race.lapsDone();
        // A timed lap against the race's fastest: faster, or
        // the first anyone completes, and it is the new fastest.
        if (car.race.lapTimed()) {
            const float lap = car.race.lastLap();
            car.lastLapFastest = fastestLap_ == 0.0f || lap < fastestLap_;
            if (car.lastLapFastest) fastestLap_ = lap;
        }
        if (car.race.passedSplit() >= 0) stampSplit(index);
        if (car.race.splitShown()) {
            car.splitDelta = car.race.splitDelta();
            ++car.splits;
        }
        // Fell off the world: back onto the line.
        if (positionOf(*car.vehicle).y < -100000.0f && !keys_ && !car.remote) recover(int(&car - cars_.data()));
        // Free roam: so too a second after it left the ground there is.
        if (!roads_.empty() && ground_ && !keys_ && !car.remote) {
            const core::Vec3 p = positionOf(*car.vehicle);
            float y = 0;
            car.overNothing =
                ground_->groundHeight(p.x, p.z, p.y + 300.0f, y, kNothingBelow) ? 0 : car.overNothing + kStep;
            if (car.overNothing > 1.0f) {
                car.overNothing = 0;
                recover(int(&car - cars_.data()));
            }
        }
        // The game's timers and recovery (docs/formats/opponents.md, "Recovery"): an AI car stuck, or
        // fallen under its line, goes back onto it (the player's on autopilot too).
        s.knocked = car.effects.knockImpulse() > 0.0f;  // (this tick's, after the physics)
        if (car.ai.tick(*car.vehicle, s, kStep) && (!car.player || autopilot_) && resetCooldown_ <= 0.0f && !keys_ &&
            !car.remote) {
            recover(index);
            resetCooldown_ = kResetCooldown;
        }
    }
    // The loose parts swing as the car moves (docs/formats/damage.md, "Loose parts"):
    // the game's track objects, on every other tick by one tick's time.
    if (contactTick()) {
        for (Car& car : cars_) car.looseParts.step(car.vehicle->placement(), car.damage, kStep);
    }
    places();
    if (elimination_ && phase_ != Phase::Countdown) eliminate();
    if (finishers_ == 0 && outs_ == 0 && phase_ == Phase::Racing) {
        beforeFinish_ = standings();
        beforeFinishTime_ = raceTime();
    }
    // Over once every player has finished (split screen: both,
    // docs/formats/split-screen.md).
    bool all = seats() > 0;
    for (const Car& car : cars_) all = all && (!car.player || car.finished);
    if (all) phase_ = Phase::Finished;
}

std::vector<RaceSession::Standing> RaceSession::standings() const {
    std::vector<Standing> out;
    out.reserve(cars_.size());
    for (const Car& car : cars_) out.push_back({car.crew, car.place, car.race.laps() > 0, car.race.raceDistance()});
    return out;
}

void RaceSession::showOffStep(Car& car, const physics::VehicleControls& c) {
    // Show Off's frame, from the go; time up finishes the car and the finish
    // follows as in any race (docs/formats/game-modes.md, "Show Off").
    if (phase_ == Phase::Countdown || car.finished) return;
    if (!showOff_.started()) showOff_.start(showOffMinutes_, showOffMultiplier_);
    const physics::Vehicle& v = *car.vehicle;
    ShowOff::Input in;
    in.localVelocity = v.localVelocity();
    in.worldVelocity = v.velocity();
    const core::Mat4 p = v.placement();
    in.forward = {p.m[2], p.m[6], p.m[10]};
    in.yawRate = v.localAngularVelocity().y;
    in.steering = c.steering;
    in.throttle = c.throttle;
    in.handbrake = c.handbrake > 0.5f;
    in.nitro = v.nitroOn();
    in.gear = v.gear();
    in.topGear = v.gear() == v.gearCount() - 1;
    in.rpm = v.rpm();
    in.topTorqueRpm = car.topTorqueRpm;
    // Tyre smoke, as the game's wheel effects decide it: a wheel and its
    // axle's average both skidding past 0.5.
    const auto& w = car.effects.wheels();
    const auto skid = [&](size_t i) { return std::clamp(w[i].slide + w[i].spin, 0.0f, 1.0f); };
    for (size_t axle = 0; axle < 2; ++axle) {
        const float a = skid(axle * 2), b = skid(axle * 2 + 1);
        if ((a > 0.5f || b > 0.5f) && (a + b) * 0.5f > 0.5f) in.smoking = true;
    }
    in.raceTime = car.race.raceTime();
    // The zone the car is in (the manager's frame records it).
    const core::Vec3 at = positionOf(v);
    // (The game's: the last unfinished zone the car is in; its crowd: the
    // first zone it is in, finished or not.)
    for (size_t i = 0; i < showOffAreas_.size(); ++i) {
        if (!showOffAreas_[i].area.contains(at)) continue;
        if (in.crowdZone < 0) in.crowdZone = int(i);
        if (i < showOff_.zones().size() && !showOff_.zones()[i].done) in.zone = int(i);
    }
    showOff_.step(in, kStep);
    if (showOff_.timeUp()) finishCar(car, Completed);
}

RaceSession::Challenge RaceSession::challengeOf(const std::string& raceType) {
    const std::string t = core::toLower(raceType);
    if (t == "timedlap") return Challenge::TimedLap;
    if (t == "perfectlap") return Challenge::PerfectLap;
    if (t == "speed") return Challenge::Speed;
    return Challenge::None;
}

void RaceSession::finishNow() {
    if (phase_ == Phase::Countdown) return;
    if (showOffMinutes_ > 0.0f) {  // a show-off: its score so far
        for (Car& car : cars_) {
            if (car.player && !car.finished) finishCar(car, Completed);
        }
        return;
    }
    std::vector<std::pair<float, Car*>> projected;
    for (Car& car : cars_) {
        if (car.finished) continue;
        // Its pace since the start, over what is left.
        const float at = car.race.distanceFromStart();
        const float pace = std::max(at - car.startDistance, 100.0f) / std::max(clock_, kStep);
        projected.push_back({clock_ + std::max(finish_ - at, 0.0f) / pace, &car});
    }
    std::sort(projected.begin(), projected.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (auto& [time, car] : projected) {
        car->finished = true;
        car->finishTime = time;
        car->place = ++finishers_;
        car->race.finishAt(time);
        if (car->seat == 0) finishReason_ = Completed;
    }
}

void RaceSession::finishRemote(int index, float raceTime) {
    Car& car = cars_[size_t(index)];
    if (car.finished) return;
    car.finished = true;
    car.finishTime = raceTime;
    car.place = ++finishers_;
    car.race.finishAt(raceTime);
}

void RaceSession::finishCar(Car& car, int reason) {
    car.finished = true;
    car.finishTime = clock_;
    car.place = ++finishers_;  // its place in the finishing order
    if (car.seat == 0) finishReason_ = reason;
}

void RaceSession::eliminate() {
    // The last car still racing, and how many are.
    Car* last = nullptr;
    int racing = 0;
    for (Car& car : cars_) {
        if (car.finished) continue;
        ++racing;
        if (!last || car.place > last->place) last = &car;
    }
    if (!last || cars_.size() < 2) return;
    bool due = false;
    const float every = eliminationEvery();
    if (every > 0.0f) {
        // Over the line first, it is a race to it for the rest.
        due = racing > 1 && finishers_ == 0 && clock_ >= every * float(outs_ + 1);
    } else {
        due = true;
        for (const Car& car : cars_) due = due && (&car == last || car.out || car.race.lapsDone() > outs_);
    }
    if (due) {
        last->finished = last->out = true;
        last->finishTime = clock_;
        last->race.finishAt(clock_);
        last->place = int(cars_.size()) - outs_;
        if (last->seat == 0) finishReason_ = Completed;
        ++outs_;
        lastOut_ = int(last - cars_.data());
        --racing;
    }
    if (every > 0.0f && racing == 1 && finishers_ == 0) {
        for (Car& car : cars_) {
            if (car.finished) continue;
            car.race.finishAt(clock_);
            finishCar(car, Completed);  // the last one left
        }
    }
}

float RaceSession::eliminationLeft() const {
    const float every = eliminationEvery();
    if (!elimination_ || every <= 0.0f || finishers_ > 0 || phase_ == Phase::Countdown) return -1.0f;
    return std::max(0.0f, every * float(outs_ + 1) - clock_);
}

float RaceSession::eliminationEvery() const {
    if (eliminationSeconds_ > 0.0f || !progressLines_[0].pointToPoint() || cars_.empty()) return eliminationSeconds_;
    // The last cut a little before a quick car's finish.
    constexpr float kPace = 34.0f, kShortest = 12.0f;  // m/s, s
    return std::max(kShortest, std::round(finish_ / 100.0f / kPace / float(cars_.size())));
}

void RaceSession::challengeStep(Car& car) {
    // The challenge's checks, at the end of the game's race clock tick
    // (docs/formats/game-modes.md, "Challenges: TimedLap, PerfectLap, Speed").
    switch (challenge_) {
        case Challenge::TimedLap:
        case Challenge::PerfectLap:
            if (car.race.lapTime() > challengeTarget_) finishCar(car, OutOfTime);
            break;
        case Challenge::Speed: {
            const float mph = car.vehicle->forwardSpeed() * kSpeedToMph;
            if (!speedReached_) {
                if (mph > challengeTarget_) {
                    speedReached_ = true;
                } else if (car.race.raceTime() > 10.0f) {
                    finishCar(car, SpeedNotReached);
                }
            } else if (mph < challengeTarget_) {
                finishCar(car, TooSlow);
            }
            break;
        }
        case Challenge::FinishSpeed:  // judged on the line (step())
        case Challenge::None:
            break;
    }
}

void RaceSession::padStep(Car& car, bool human) {
    // The pad's rules for the human's car (docs/formats/force-feedback.md):
    // the landings and upshifts it notices, then the motors, held.
    const physics::Vehicle& v = *car.vehicle;
    int down = 0;
    for (const CarEffects::Wheel& w : car.effects.wheels()) down += w.contact ? 1 : 0;
    const bool touchdown = down > car.wheelsDown;
    car.wheelsDown = down;
    if (v.gear() > car.lastGear) car.upshiftSteps = 2;
    car.lastGear = v.gear();
    const bool upshift = car.upshiftSteps > 0;
    if (car.upshiftSteps > 0) --car.upshiftSteps;
    if (!human || phase_ == Phase::Countdown) return;
    PadCar p;
    p.forwardSpeed = std::fabs(v.forwardSpeed());
    p.averageSpin = car.effects.averageSpin();
    p.averageSlide = car.effects.averageSlide();
    p.averageLateral = car.effects.averageLateral();
    p.bodyContact = car.bodyContact;
    p.crash = car.crash;
    p.touchdown = touchdown;
    p.upshift = upshift;
    p.autoGearsOption = autoGears_;  // player 1's for every player (split-screen.md)
    p.steeringDamaged = car.damage.steeringDamaged();
    p.nitro = v.nitroOn();
    p.extremeNitro = extremeNitro_;
    p.joltChance = car.offroad.joltChance();
    p.jolt = car.offroad.jolted();
    const size_t seat = size_t(std::max(car.seat, 0));
    const PadRumble r = padRules_[seat].step(p, kStep);
    padRumble_[seat].low = std::max(padRumble_[seat].low, r.low);
    padRumble_[seat].high = std::max(padRumble_[seat].high, r.high);
}

void RaceSession::knock(Car& car, bool human, bool contactTick) {
    // A hard knock dents the car and the one it hit (docs/formats/damage.md, "Knocks"): not before
    // 0.25 s of racing, not once finished. On every other tick only (the
    // game's body contacts); between them the crash's jolt still falls.
    if (!contactTick) {
        if (car.crash > 0.0f) car.crash = std::max(0.0f, car.crash - 5.0f * kStep);
        return;
    }
    const physics::Vehicle& v = *car.vehicle;
    const float impulse = car.effects.knockImpulse();
    // The crash the force feedback reads: gone with a step of no contact or
    // only a light knock (below 50).
    const size_t rigid = v.rigidContactCount();  // the game's knocks read the rigid contacts only
    car.bodyContact = rigid > 0 && impulse >= kLightKnock;
    if (!car.bodyContact) car.crash = 0.0f;
    if (impulse <= 0.0f || phase_ == Phase::Countdown || clock_ <= 0.25f || car.finished) return;
    if (rigid == 0) return;
    const physics::Vehicle::BodyContactDetail contact = v.rigidContactDetail(car.damage.pickContact(rigid));
    CarDamage::Knock k;
    k.impulse = impulse;
    k.point = contact.point;
    k.normal = contact.normal;
    k.upsideDown = v.placement().m[5] < 0.0f;  // its up points down (GUESS on the game's test)
    CarDamage* other = nullptr;
    for (Car& o : cars_) {
        if (o.vehicle.get() == contact.other) other = &o.damage;
    }
    const float amount = car.damage.knock(k, !human, other);
    const bool dented = amount > 0.0f;
    // A career race: a knock by a car of the player's crew into a rival's
    // car ahead (or level) going over 5 m/s counts against that crew
    // (docs/formats/career.md, "Respect").
    // Its crew mate's speech marks it: a knock with no car (soft up to 0.5,
    // else hard), or by such a car ahead.
    if (dented && careerGrid_ && car.crew == 0) {
        const int mark = amount > 0.5f ? 2 : 1;
        bool byCar = false;
        for (const Car& o : cars_) {
            if (o.vehicle.get() != contact.other) continue;
            byCar = true;
            if (o.place <= car.place && o.vehicle->forwardSpeed() > 5.0f) {
                if (o.crew > 0 && o.crew < int(contacts_.size())) contacts_[size_t(o.crew)] += amount > 0.5f ? 10 : 2;
                car.carMark = mark;
            }
        }
        if (!byCar) car.wallMark = mark;
    }
    // Contacts going on without a new damaging knock: it falls 5 a second.
    if (!dented && car.crash > 0.0f) car.crash = std::max(0.0f, car.crash - 5.0f * kStep);
    if (dented) {
        car.crash = kCrashJolt;
        const float length = std::sqrt(core::dot(contact.point, contact.point));
        car.crashDirection = contact.point * (1.0f / (length + 1.19e-7f));
    }
    // A PerfectLap ends on the player's first such crash.
    if (dented && car.player && challenge_ == Challenge::PerfectLap) finishCar(car, Crashed);
}

void RaceSession::stampSplit(int index) {
    // Splits, as the game's race progress stamps them: the player's car stamps every split
    // and learns how far behind the car ahead it is; another car tells the
    // player's car how far behind it is, and stamps the split only when it
    // is ahead of the player's car.
    Car& car = cars_[size_t(index)];
    SplitStamp& stamp = splitStamps_[car.race.passedSplit()];
    const float now = car.race.raceTime();
    const bool known = stamp.car >= 0 && stamp.car < int(cars_.size()) && stamp.time != 0.0f;
    if (car.player) {
        // (The HUD shows it at a split after the start line.)
        if (known && cars_[size_t(stamp.car)].place < car.place && car.race.passedSplit() != 0) {
            car.gapAhead = now - stamp.time;
            ++car.gapsAhead;
        }
        stamp = {now, index};
        return;
    }
    if (known) {
        Car& other = cars_[size_t(stamp.car)];
        if (other.player && other.place < car.place) {
            other.gapBehind = now - stamp.time;
            ++other.gapsBehind;
        }
    }
    stamp = {};
    const int player = playerIndex();
    if (player >= 0 && car.place < cars_[size_t(player)].place) stamp = {now, index};
}

std::vector<AiDriver::Neighbour> RaceSession::neighbours(int index) const {
    // How an AI driver sees the others: each other car in this car's frame, the race
    // gap between them, and how soon they meet.
    const Car& me = cars_[size_t(index)];
    const ProgressLine& fast = progressLines_[0];
    const float lap = fast.lapLength();
    // On a point-to-point route a car before the start or past the finish
    // counts as at 0.
    const auto lapDistance = [&](const Car& c) {
        const RaceProgress& r = c.race;
        if (fast.pointToPoint() && (r.next() == 0 || r.next() > fast.finish() || r.laps() == 0)) return 0.0f;
        return r.lapDistance();
    };
    const core::Mat4 m = me.vehicle->placement();
    const core::Vec3 here{m.m[3], m.m[7], m.m[11]};
    const core::Vec3 right{m.m[0], m.m[4], m.m[8]}, up{m.m[1], m.m[5], m.m[9]}, ahead{m.m[2], m.m[6], m.m[10]};
    const core::Vec3 myVelocity = me.vehicle->velocity();
    const float mine = lapDistance(me);

    std::vector<std::pair<float, AiDriver::Neighbour>> sorted;
    for (size_t j = 0; j < cars_.size(); ++j) {
        if (int(j) == index || cars_[j].out) continue;
        const Car& other = cars_[j];
        const core::Mat4 o = other.vehicle->placement();
        const core::Vec3 d{o.m[3] - here.x, o.m[7] - here.y, o.m[11] - here.z};
        AiDriver::Neighbour n;
        n.local = {core::dot(d, right), core::dot(d, up), core::dot(d, ahead)};
        const core::Vec3 dm = d * 0.01f;  // m
        const float closing = core::dot(myVelocity - other.vehicle->velocity(), dm);
        n.timeToContact = closing > 0.0f ? core::dot(dm, dm) / closing : 100000.0f;
        n.forwardSpeed = other.vehicle->forwardSpeed();
        const float theirs = lapDistance(other);
        n.gap = theirs - mine;
        if (std::fabs(n.gap) > 0.5f * lap) n.gap += mine <= 0.5f * lap ? -lap : lap;  // the nearer way round
        n.aheadOnLap = theirs > mine;
        n.line = other.ai.line();
        n.player = other.player;
        n.teammate = other.crew == me.crew;
        n.car = int(j);
        // Cars up to 10 m behind first, then ahead by distance, then the rest.
        sorted.push_back({n.gap < -1000.0f ? n.gap + 999999.0f : n.gap, n});
    }
    std::stable_sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<AiDriver::Neighbour> out;
    for (const auto& e : sorted) out.push_back(e.second);
    return out;
}

void RaceSession::places() {
    // As the game places them: every car by race distance, furthest first
    // (finished cars count too), and each car still racing takes
    // its place in that order. Finished cars keep their finishing place.
    std::vector<int> byDistance(cars_.size());
    for (size_t i = 0; i < byDistance.size(); ++i) byDistance[i] = int(i);
    std::stable_sort(byDistance.begin(), byDistance.end(), [&](int a, int b) {
        return cars_[size_t(a)].race.raceDistance() > cars_[size_t(b)].race.raceDistance();
    });
    int rank = 0;
    for (const int i : byDistance) {
        Car& car = cars_[size_t(i)];
        if (car.out) continue;  // (its place is behind them all)
        ++rank;
        if (!car.finished) car.place = rank;
    }
    trackLeader();
}

int RaceSession::lastFinisher() const {
    for (size_t i = 0; i < cars_.size(); ++i) {
        if (cars_[i].finished && !cars_[i].out && cars_[i].place == finishers_) return int(i);
    }
    return -1;
}

void RaceSession::setDriver(int index, int crew, const std::string& name, int member, int mate) {
    Car& car = cars_[size_t(index)];
    car.crew = crew;
    car.driverName = name;
    car.member = member;
    car.mate = mate;
}

void RaceSession::trackLeader() {
    // The lead tracker, once a race update: the pause counts down 0.02 a call
    // (not by time), the hold by the frame's time.
    if (leadPause_ != 0.0f) leadPause_ = std::clamp(leadPause_ - 0.02f, 0.0f, 5.0f);
    if (leadTiming_) {
        leadHold_ -= kStep;
        if (leadHold_ < 0.0f) {
            leader_ = leading_;
            ++leadChanges_;
            leadPause_ = 2.0f;
            leadTiming_ = false;
        }
    }
    if (cars_.empty()) return;
    // Down the order, the pause checked at each car: a new car in first
    // place is timed; an AI car that wiped out is announced (and pauses
    // the rest).
    const std::vector<int> byPlace = order();
    for (size_t i = 0; i < byPlace.size(); ++i) {
        if (leadPause_ != 0.0f) continue;
        const int e = byPlace[i];
        if (i == 0 && e != leading_) {
            leading_ = e;
            leadHold_ = 2.0f;
            leadTiming_ = true;
        }
        const Car& c = cars_[size_t(e)];
        if (!c.player && c.ai.spun() && e != wipedOut_) {
            wipedOut_ = e;
            ++wipeOuts_;
            leadPause_ = 2.0f;
        }
    }
}

std::vector<int> RaceSession::order() const {
    std::vector<int> o(cars_.size());
    for (size_t i = 0; i < o.size(); ++i) o[i] = int(i);
    std::stable_sort(o.begin(), o.end(), [&](int a, int b) { return cars_[size_t(a)].place < cars_[size_t(b)].place; });
    return o;
}

void RaceSession::recover(int index) {
    // The first point from here along the line with ground under it (the
    // racing line can leave the track's collision at tight corners).
    Car& car = cars_[size_t(index)];
    ++car.recovers;
    if (!roads_.empty() && recoverOnRoad(car)) return;
    for (int step = 0; step <= 40; ++step) {
        const float d = car.progress.lineDistance() + float(step) * 500.0f;
        const core::Vec3 p = line_.pointAt(d);
        float y = p.y;
        if (ground_ && (!ground_->groundHeight(p.x, p.z, p.y + 300.0f, y) || std::fabs(y - p.y) > 500.0f)) continue;
        const core::Vec3 dir = line_.directionAt(d);
        car.vehicle->place({p.x, y + 5.0f, p.z}, std::atan2(dir.x, dir.z));
        car.progress.update(line_, positionOf(*car.vehicle));
        return;  // the race count catches up over the points it passed, one a step
    }
}

bool RaceSession::recoverOnRoad(Car& car) {
    const core::Vec3 at = positionOf(*car.vehicle);
    const assets::District::RoadPoint* nearest = nullptr;
    float best = 0, height = 0;
    for (const auto& road : roads_) {
        const float x = road.position[0] - at.x, z = road.position[2] - at.z, away = x * x + z * z;
        if (nearest && away >= best) continue;
        float y = road.position[1];
        if (ground_ && !ground_->groundHeight(road.position[0], road.position[2], y + 300.0f, y)) continue;
        nearest = &road;
        best = away;
        height = y;
    }
    if (!nearest) return false;
    const core::Mat4 m = car.vehicle->placement();
    const bool back = m.m[2] * nearest->along[0] + m.m[10] * nearest->along[2] < 0;
    car.vehicle->place({nearest->position[0], height + 5.0f, nearest->position[2]},
                       std::atan2(nearest->along[0], nearest->along[2]) + (back ? 3.14159265f : 0.0f));
    car.progress.update(line_, positionOf(*car.vehicle));
    return true;
}

} // namespace game
