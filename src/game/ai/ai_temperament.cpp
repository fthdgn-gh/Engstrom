#include "game/ai/ai_temperament.h"

#include <algorithm>
#include <cmath>

namespace game {

namespace {

// Pace.
constexpr float kNoPlayer = 0.1f;          // skill off with no player in the race (generic drivers)
constexpr float kModeStart = 5.0f;         // s of racing before the driver mode counts
constexpr float kAttackNamed = 0.2f;       // mode 2 ("high aggression"): skill added, named drivers ...
constexpr float kAttackGeneric = 0.28f;    // ... and generic ones
constexpr float kSampleRate = 0.05f;       // looks at the player a second, on average
constexpr int kNoPlayerPlace = 4;          // the player's place when there is none
constexpr float kHardSkill = 0.75f;        // HARD: the base skill x this ...
constexpr float kHardSkillFloor = 0.25f;   // ... plus this
constexpr float kCatchUp = 0.35f;          // skill added behind the player, in full 100 m back
constexpr float kHardCatchUp = 0.5f;       // ... on HARD
constexpr float kCatchUpRange = 100.0f;    // m
constexpr float kEaseOff = 0.3f;           // skill taken off far ahead of the player
constexpr float kHardEaseOff = 0.1f;       // ... on HARD
constexpr float kEaseOffFrom = 10.0f;      // m ahead of the player where easing off starts ...
constexpr float kEaseOffFull = 150.0f;     // ... and is full
constexpr float kEaseOffThrottle = 0.2f;   // of it off the throttle too
constexpr float kAiLevelThrottle = 0.25f;  // a negative AILevel also cuts the throttle

// Mistakes.
constexpr float kCalm = 5.0f;           // s after a mistake before the next
constexpr float kSpinTime = 1.2f;       // s
constexpr float kWobbleTime = 0.3f;     // s
constexpr float kSpinChance = 0.09f;    // of mistakes
constexpr float kMistakeSpeed = 10.0f;  // m/s: no mistakes slower
constexpr float kMistakeSteering = 0.1f;
constexpr float kNamedRarer = 10.0f;  // a named driver with the player ahead
constexpr float kHardRarer = 5.0f;    // a named driver on HARD (on top of the above)
constexpr float kSpunDown = 5.0f;     // m/s: the spin is over

// Nitro.
constexpr float kFullTank = 15.0f;  // s
constexpr float kRationLaps = 15.0f;

} // namespace

void Pace::update(const Input& in, Dice& dice, float seconds, float& throttle) {
    skill_ = in.hard ? in.baseSkill * kHardSkill + kHardSkillFloor : in.baseSkill;
    if (in.playerPlace == 0 && !in.named) skill_ -= kNoPlayer;
    // The driver mode: every driver attacks once the race is under way
    // (docs: the switch to the calmer mode is not decoded).
    if (in.raceTime > kModeStart) skill_ += in.named ? kAttackNamed : kAttackGeneric;

    // Now and then it looks at where it is against the player.
    if (dice.roll() < seconds * kSampleRate) {
        sampledPlace_ = in.place;
        if (in.cars) {
            for (const CarNearby& n : *in.cars)
                if (n.player) sampledGap_ = n.gap * 0.01f;
        }
    }
    const int playerPlace = in.playerPlace > 0 ? in.playerPlace : kNoPlayerPlace;
    if (playerPlace < sampledPlace_) {
        // Behind the player: catch up.
        const float catchUp = in.hard ? kHardCatchUp : kCatchUp;
        skill_ += sampledGap_ <= kCatchUpRange ? sampledGap_ / kCatchUpRange * catchUp : catchUp;
    } else {
        // Ahead: ease off the further the player is behind.
        const float behind = -sampledGap_;
        const float most = in.hard ? kHardEaseOff : kEaseOff;
        float ease = most;
        if (behind <= kEaseOffFull)
            ease = behind > kEaseOffFrom ? (behind - kEaseOffFrom) / (kEaseOffFull - kEaseOffFrom) * most : 0.0f;
        throttle *= 1.0f - ease * kEaseOffThrottle;
        skill_ -= ease;
    }

    const float level = in.aiLevel * 0.01f;
    skill_ += level;
    if (level < 0.0f) throttle *= 1.0f + level * kAiLevelThrottle;
    skill_ = std::clamp(skill_, 0.0f, 1.0f);
    throttle = std::clamp(throttle, 0.0f, 1.0f);
}

void Mistakes::update(DriverDecision& d, const Input& in, Dice& dice, float seconds) {
    if (left_ == 0.0f) {
        // Ready for one: a chance each frame while steering at speed.
        float every = every_;
        if (in.named && in.playerPlace > 0 && in.playerPlace < in.place) every *= kNamedRarer;
        if (in.named && in.hard) every *= kHardRarer;
        if (std::fabs(d.steering) > kMistakeSteering && in.speed > kMistakeSpeed && dice.roll() * every < seconds) {
            spin_ = dice.roll() < kSpinChance;
            left_ = (spin_ ? kSpinTime : kWobbleTime) + kCalm;
            side_ = d.steering > 0.0f ? 1.0f : -1.0f;
        }
        return;
    }
    left_ = std::max(0.0f, left_ - seconds);
    if (left_ <= kCalm) return;
    if (spin_) {
        d.steering = side_;
        d.handbrake = 1.0f;
        d.brake = 0.0f;
        if (in.forward < kSpunDown) left_ = kCalm;
    } else {
        d.steering = -0.2f * side_;
        d.handbrake = 0.7f;
        d.throttle = 0.7f;
        d.brake = 0.5f;
    }
}

void NitroPolicy::update(physics::Vehicle& car, const Input& in, Dice& dice, float seconds) {
    if (in.extremeNitro) {
        car.setNitroLeft(kFullTank);
        firing_ = in.lastThrottle > 0.95f;
        return;
    }
    if (in.finished) {
        firing_ = false;
        return;
    }
    if (car.upgrades().nitroAmount <= 0.0f) return;  // none fitted
    if (car.nitroLeft() <= 0.0f) {                   // empty: off for 10 s
        firing_ = false;
        timer_ = 10.0f;
        return;
    }
    // A named driver keeps enough for the laps left.
    if (firing_ && in.named) {
        const int lapsLeft = in.raceLaps - in.laps;
        if (float(lapsLeft) * (kRationLaps / float(std::max(1, in.raceLaps))) > car.nitroLeft()) firing_ = false;
    }
    timer_ -= seconds;
    if (timer_ > 0.0f) return;

    const bool straight = in.bend < 0.32f && car.forwardSpeed() > (in.sprint ? 5.0f : 10.0f) &&
                          in.lastThrottle >= 0.9f &&
                          std::fabs(car.localAngularVelocity().y) < 0.1f &&  // hardly turning
                          in.averageSlide < 0.1f;                            // not sliding
    const bool attacking = true;  // the driver mode (docs: always the attacking one here)
    const auto retry = [&](float usual) { return in.sprint ? 0.1f + 0.25f * dice.roll() : usual; };

    if (!in.named) {
        firing_ = straight && (in.sprint || attacking);
        timer_ = firing_ ? 0.5f : retry(1.0f);
        return;
    }
    if (!((attacking || in.sprint) && straight)) {
        firing_ = false;
        timer_ = retry(5.0f);
        return;
    }
    if (in.sprint) {
        firing_ = true;
        timer_ = 0.5f;
        return;
    }
    // Going past the car ahead on the attack line, or now and then anyway.
    bool go = false;
    if (in.first && in.attackLine)
        go = in.first->local.z > -600.0f && in.first->local.z < 1800.0f && std::fabs(in.first->local.x) > 250.0f;
    if (!go) go = dice.roll() < 0.75f / float(std::max(1, in.raceLaps));
    firing_ = go;
    timer_ = go ? 2.0f : 7.0f * dice.roll();
}

} // namespace game
