#include "game/ai/ai_traffic.h"

#include "game/ai/race_line_geometry.h"

#include <algorithm>
#include <cmath>

namespace game {

namespace {

constexpr float kPi = 3.14159265f;

constexpr float kFollowBehind = -1000.0f, kFollowAhead = 2000.0f;  // cm of gap to the car it passes
constexpr float kLineChangeRoom = 800.0f;                          // cm from that car to change line
constexpr float kLineLock = 3.0f;                                  // s

constexpr float kSide = 250.0f;          // cm sideways: a car within this is in the way
constexpr float kAlongside = 300.0f;     // cm ahead or behind: alongside
constexpr float kAvoid = 0.25f;          // steering away from a car alongside
constexpr float kAhead = 150.0f;         // cm: a car further ahead than this is in front
constexpr float kClose = 900.0f;         // cm ahead: too close, brake hard
constexpr float kReactTime = 2.5f;       // s to contact that makes it brake in a bend
constexpr float kBendTraffic = 0.3f;     // bend measure above which it brakes for traffic
constexpr float kMoving = 2.0f;          // m/s: slower, it ignores traffic
constexpr float kStoppedSpeed = 1.788f;  // m/s (4 mph): stopped behind a car
constexpr float kSwerveTime = 1.5f;      // s
constexpr float kSwerveThrottle = 0.9f;
constexpr float kSprintReach = 500.0f;  // cm sideways the Sprint steer-around reaches
constexpr float kSprintFar = 2400.0f;   // cm ahead: nearer, steering round wins outright
constexpr float kBlockedRate = 2.0f;    // blocked meter a second while held up
constexpr float kHornHold = -5.0f;      // s

float sign(float v) {
    return v < 0.0f ? -1.0f : 1.0f;
}

} // namespace

bool LineChoice::takeNearest(const ProgressLine* const lines[2], const RaceProgress& progress, core::Vec3 position) {
    float off[2];
    for (int l = kFastLine; l <= kAttackLine; ++l)
        off[l] = std::fabs(offsetFrom(LinePlace::of(*lines[l], progress), position).offset);
    const int nearest = off[kAttackLine] < off[kFastLine] ? kAttackLine : kFastLine;
    if (nearest == line_) return false;
    line_ = nearest;
    return true;
}

bool LineChoice::pass(const CarNearby* first) {
    int wanted = line_;
    if (!first) {
        wanted = kFastLine;
    } else if (first->gap > kFollowBehind && first->gap < kFollowAhead && first->aheadOnLap) {
        if (lock_ == 0.0f) wanted = first->line == kFastLine ? kAttackLine : kFastLine;
    } else {
        wanted = kFastLine;
        lock_ = 0.0f;
    }
    if (wanted == line_ || (first && std::fabs(first->gap) < kLineChangeRoom)) return false;
    line_ = wanted;
    lock_ = kLineLock;
    return true;
}

void LineChoice::elapse(float seconds) {
    lock_ = std::max(0.0f, lock_ - seconds);
}

float Traffic::steerAround(float angle, const std::vector<CarNearby>& cars, bool sprint) const {
    for (const CarNearby& n : cars) {
        // Away from a car alongside that is ahead on the lap.
        if (std::fabs(n.local.x) < kSide && std::fabs(n.local.z) < kAlongside && n.aheadOnLap)
            angle += n.local.x >= 0.0f ? -kAvoid : kAvoid;
        // The swerve, once for every car listed (docs: as the game adds it).
        if (swerve_ != 0.0f) angle += swerveSide_ * swerve_;
        // A Sprint: round a car ahead about to be caught, harder the more it is in line.
        if (sprint && n.local.z > 2.0f * kAlongside && n.timeToContact < kReactTime) {
            const float k = (1.0f - 0.5f * n.timeToContact) * kPi / 8.0f;
            float round = 0.0f;
            if (n.local.x > -kSprintReach && n.local.x < 0.0f) round = (1.0f + n.local.x / kSprintReach) * k;
            if (n.local.x > 0.0f && n.local.x < kSprintReach) round = -(1.0f - n.local.x / kSprintReach) * k;
            if (sign(round) == sign(angle)) {
                angle += round;
            } else if (std::fabs(angle) < std::fabs(round) || n.local.z < kSprintFar) {
                angle = round;
            }
        }
    }
    return angle;
}

void Traffic::yield(Pedals& pedals, const std::vector<CarNearby>* cars, const Road& road, float seconds) {
    bool swerveStarted = false;
    if (cars && road.speed > kMoving) {
        for (const CarNearby& n : *cars) {
            const bool inLane = std::fabs(n.local.x) < kSide;
            if (n.local.z > kAhead && n.forwardSpeed < road.speed && inLane) {
                // A slower car in front: don't run into it in a bend.
                if (n.timeToContact < kReactTime && road.bend > kBendTraffic) {
                    pedals.brake = std::clamp(1.0f - n.timeToContact / kReactTime, 0.0f, 1.0f);
                    pedals.throttle = 0.0f;
                }
                if (n.local.z < kClose) {
                    pedals.throttle = 0.0f;
                    pedals.brake = 1.0f;
                    if (!n.teammate) blocked_ += kBlockedRate * seconds;  // a rival holding it up
                    if (road.speed < kStoppedSpeed && road.raceTime > 1.25f && swerve_ == 0.0f) {
                        // Stopped behind it: swerve out, away from the side it is off its line.
                        swerve_ = kSwerveTime;
                        swerveSide_ = road.lineOffset >= 0.0f ? -1.0f : 1.0f;
                        swerveStarted = true;
                    }
                }
            }
            if (inLane && std::fabs(n.local.z) < kAlongside && n.aheadOnLap) {
                // Let a car alongside go; brake when touching it ("Backing_off").
                pedals.throttle = 0.0f;
                if (road.touchingCars && !road.sprint) {
                    pedals.brake = 1.0f;
                    blocked_ += kBlockedRate * seconds;  // touching: any car
                }
                if (!n.teammate) blocked_ += kBlockedRate * seconds;
            }
        }
    }
    if (swerve_ > 0.0f) {
        pedals.throttle = kSwerveThrottle;
        pedals.brake = 0.0f;
        if (!swerveStarted && swerve_ < 0.5f) swerve_ = 0.0f;
    }
}

bool Traffic::horn(float seconds) {
    if (hornTimer_ < 0.0f && (swerve_ > 0.0f || blocked_ > 0.0f)) {
        hornTimer_ = kHornHold;
        return true;
    }
    hornTimer_ -= seconds;
    if (hornTimer_ < kHornHold) hornTimer_ = float(hornRandom_() % 10);
    return false;
}

void Traffic::elapse(float seconds) {
    swerve_ = std::clamp(swerve_ - seconds, 0.0f, 2.0f);
    blocked_ = std::clamp(blocked_ - seconds, 0.0f, 10.0f);
}

} // namespace game
