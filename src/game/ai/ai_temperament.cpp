#include "game/ai/ai_temperament.h"

#include <algorithm>
#include <cmath>

namespace game {

namespace {

// Driver modes.
constexpr float kRise = 1.4f;          // the meter's rise a second while attacking, over the aggression
constexpr float kFall = 0.0005f;       // its fall a second while steady, times the aggression (x3 easing off)
constexpr float kFar = 90.0f;          // m: the cars around, near and far
constexpr float kAlone = 100.0f;       // m: nobody this near behind (and none ahead): ease off
constexpr float kFight = 50.0f;        // m: a car this near: a fight
constexpr float kNone = 1000.0f;       // m: no car
constexpr float kDecision = 0.2f;      // s between decisions
constexpr float kHot = 1.9f;           // meter: mistakes come at once
constexpr float kMistakeHold = 5.0f;   // s a crew's driver keeps mode 0 after a mistake
constexpr float kDefend = 15.0f;       // m behind: a car pressing a driver ahead of the player
constexpr float kDefendSpeed = 20.0f;  // m/s

// Pace.
constexpr float kNoPlayer = 0.1f;         // skill off with no player in the race (generic drivers)
constexpr float kModeStart = 5.0f;        // s of racing before the driver mode counts
constexpr float kAttackNamed = 0.2f;      // mode 2 ("high aggression"): skill added, named drivers ...
constexpr float kAttackGeneric = 0.28f;   // ... and generic ones
constexpr float kEaseSkill = 0.2f;        // mode 0 (easing off): skill taken off
constexpr float kSampleRate = 0.05f;      // looks at the player a second, on average
constexpr int kNoPlayerPlace = 4;         // the player's place when there is none
constexpr float kHardSkill = 0.75f;       // HARD: the base skill x this ...
constexpr float kHardSkillFloor = 0.25f;  // ... plus this
constexpr float kCatchUp = 0.35f;         // skill added behind the player, in full 100 m back
constexpr float kHardCatchUp = 0.5f;      // ... on HARD
constexpr float kCatchUpRange = 100.0f;   // m
constexpr float kEaseOff = 0.3f;          // skill taken off far ahead of the player
constexpr float kHardEaseOff = 0.1f;      // ... on HARD
constexpr float kEaseOffFrom = 10.0f;     // m ahead of the player where easing off starts ...
constexpr float kEaseOffFull = 150.0f;    // ... and is full
constexpr float kEaseOffThrottle = 0.2f;  // of it off the throttle too
constexpr float kRivalThrottle = 0.25f;   // a mod's lower skill's share on the throttle (AILevel's)

// Mistakes.
constexpr float kCalm = 5.0f;           // s after a mistake before the next
constexpr float kSpinTime = 1.2f;       // s
constexpr float kWobbleTime = 0.3f;     // s
constexpr float kSpinChance = 0.09f;    // of mistakes
constexpr float kMistakeSpeed = 10.0f;  // m/s: no mistakes slower
constexpr float kMistakeSteering = 0.1f;
constexpr float kNamedRarer = 10.0f;    // a named driver with the player ahead
constexpr float kHardRarer = 5.0f;      // a named driver on HARD (on top of the above)
constexpr float kGenericRarer = 10.0f;  // a generic driver
constexpr float kSpunDown = 5.0f;       // m/s: the spin is over

// Nitro.
constexpr float kFullTank = 15.0f;  // s
constexpr float kRationLaps = 15.0f;

} // namespace

void GridRevs::start(Dice& dice) {
    const auto tenth = [&] { return float(int(dice.roll() * 9.999f)); };  // the game's rand() % 10
    value_[0] = 0.5f + 0.05f * tenth();
    time_[0] = 0.1f + 0.025f * tenth();
    value_[1] = 0.04f * tenth();
    time_[1] = 0.1f + 0.025f * tenth();
    pair_ = 1;
    timer_ = 0.0f;
    chance_ = 0.7f;
}

float GridRevs::update(float countdown, float seconds, Dice& dice) {
    timer_ -= seconds;
    if (timer_ <= 0.0f) {
        const float draw = float(int(dice.roll() * 9.999f)) / 11.0f;
        pair_ = draw <= chance_ ? 1 : 1 - pair_;
        timer_ = time_[pair_];
    }
    // The last 8 s: the on blips grow (a step of 1/60 s, as the game's
    // frames), the switches to off thin out.
    if (countdown < 8.0f) {
        const float k = (8.0f - countdown) / 8.0f;
        chance_ = std::max(0.0f, 0.7f - k);
        const float steps = seconds * 60.0f;
        value_[0] += k / 75.0f * steps;
        time_[0] += k / 100.0f * steps;
    }
    return std::clamp(value_[pair_], 0.0f, 1.0f);
}

void DriverMode::start(bool named, Dice& dice) {
    mode_ = named ? 2 : 1;
    meter_ = above_ = 0.0f;
    easeState_ = 0;
    easeTime_ = 0.0f;
    decide_ = float(int(dice.roll() * 4.999f) + 1);  // 1..5 s
}

void DriverMode::update(const Input& in, float seconds) {
    // A crew's driver decides every 0.2 s (at once again after a change);
    // a teammate close behind makes it ease off for 10 s instead. Anyone
    // else keeps its mode, but eases off the same way from mode 0.
    if (!in.named && in.teammateBehind && mode_ == 0) {
        startEaseOff(2);
        decide_ = 10.0f;
    }
    if (in.named) {
        decide_ -= seconds;
        if (decide_ <= 0.0f && in.teammateBehind) {
            startEaseOff(2);
            decide_ = 10.0f;
        } else if (decide_ <= 0.0f) {
            const float a = in.gapAhead < 0.0f ? kNone : in.gapAhead;
            const float b = in.gapBehind < 0.0f ? kNone : in.gapBehind;
            int situation = 1;
            if (a > kFar) {
                if (b > kFar && in.gapAhead < 0.0f && b > kAlone) {
                    situation = 0;
                } else if (b < kFight) {
                    situation = 2;
                }
            } else if ((b < kFar && (a < kFight || b < kFight)) || (b > kFar && a < kFight)) {
                situation = 2;
            }
            if (in.sprint) situation = 2;
            int mode = mode_;
            if (situation == 0) {
                mode = 0;
            } else if (situation == 1) {
                mode = meter_ < 0.5f ? 2 : meter_ <= 1.5f ? 1 : 0;
            } else if (meter_ < 1.75f) {
                mode = 2;
            } else if (meter_ > 1.99f && above_ > 5.0f) {
                mode = 1;
            }
            decide_ = mode != mode_ ? -1.0f : kDecision;
            mode_ = mode;
        }
    }
    // The forced ease-off: mode 0 for its 10 s.
    if (easeState_ != 0) {
        easeTime_ += seconds;
        if (easeTime_ < 10.0f) {
            mode_ = 0;
        } else {
            easeState_ = 0;
            easeTime_ = 0.0f;
        }
    }

    // The meter: filling while attacking, faster under pressure; draining
    // otherwise. The pressure from the nearer of the car ahead (its gap
    // counted twice) and the car behind (the game reads that gap unsigned,
    // so only a car within a metre counts).
    above_ = meter_ > kHot ? above_ + seconds : 0.0f;
    const float aggression = std::max(in.aggression, 1.0f);
    if (mode_ == 2) {
        const float ahead = in.gapAhead < 0.0f ? 10000.0f : 2.0f * std::trunc(in.gapAhead);
        const float behind = in.gapBehind < 0.0f || in.gapBehind >= 1.0f ? 10000.0f : 0.0f;
        const float d = std::min(ahead, behind);
        float f = d <= 50.0f ? 2.0f - 0.02f * d : 1.0f / float(std::max(in.place, 1));
        const int playerPlace = in.playerPlace > 0 ? in.playerPlace : 8;
        if (in.place < playerPlace && in.speed > kDefendSpeed && in.gapBehind >= 0.0f && in.gapBehind < kDefend)
            f = 2.5f;
        if (in.named && in.playerPlace > 0 && in.place > in.playerPlace) f *= 0.3f;
        meter_ += f * kRise / aggression * seconds;
    } else {
        meter_ -= (mode_ == 0 ? 3.0f : 1.0f) * kFall * aggression * seconds;
    }
    meter_ = in.finished ? 0.0f : std::clamp(meter_, 0.0f, 2.0f);
}

void DriverMode::afterMistake(bool named, bool spin) {
    decide_ = 0.0f;
    if (named && meter_ > kHot) {
        mode_ = 0;
        meter_ -= 0.5f;
        decide_ = kMistakeHold;
    }
    if (spin) {
        decide_ = 0.0f;
        if (!named) meter_ = 0.0f;
    }
}

void DriverMode::order(int step, int cap) {
    easeState_ = 0;
    easeTime_ = 0.0f;
    const int mode = std::clamp(mode_ + step, 0, std::max(cap, 0));
    if (mode != mode_) decide_ = -1.0f;
    mode_ = mode;
}

bool DriverMode::exhausted(bool named) const {
    return !named && mode_ == 2 && meter_ > kHot && above_ > 5.0f;
}

float DriverMode::mistakeInterval() const {
    if (meter_ > kHot && mode_ != 0) return 0.5f;
    return mode_ == 1 ? (2.0f - meter_) * 100.0f + 12.0f : mode_ == 2 ? (2.0f - meter_) * 20.0f + 0.5f : 200.0f;
}

void Pace::update(const Input& in, Dice& dice, float seconds, float& throttle) {
    skill_ = in.hard ? in.baseSkill * kHardSkill + kHardSkillFloor : in.baseSkill;
    if (in.playerPlace == 0 && !in.named) skill_ -= kNoPlayer;
    // The driver mode, once the race is 5 s old: attacking adds skill;
    // steady and easing off take some throttle (a crew's driver's only on
    // NORMAL), easing off skill too.
    if (in.raceTime > kModeStart) {
        if (in.mode == 2) {
            skill_ += in.named ? kAttackNamed : kAttackGeneric;
        } else if (in.mode == 0) {
            skill_ -= kEaseSkill;
            if (!in.named) {
                throttle *= 0.96f;
            } else if (!in.hard) {
                throttle *= 0.98f;
            }
        } else if (!in.named || !in.hard) {
            throttle *= 0.99f;
        }
    }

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
        const float catchUp = (in.hard ? kHardCatchUp : kCatchUp) * in.rivals.catchUp;
        skill_ += sampledGap_ <= kCatchUpRange ? sampledGap_ / kCatchUpRange * catchUp : catchUp;
    } else {
        // Ahead: ease off the further the player is behind.
        const float behind = -sampledGap_;
        const float most = (in.hard ? kHardEaseOff : kEaseOff) * in.rivals.easeOff;
        float ease = most;
        if (behind <= kEaseOffFull)
            ease = behind > kEaseOffFrom ? (behind - kEaseOffFrom) / (kEaseOffFull - kEaseOffFrom) * most : 0.0f;
        throttle *= 1.0f - ease * kEaseOffThrottle;
        skill_ -= ease;
    }

    const float level = in.aiLevel * 0.01f;
    skill_ += level + in.skillBonus;
    if (level < 0.0f) throttle *= 1.0f + level * in.aiLevelThrottle;
    // A mod's: as an AILevel of its own.
    skill_ += in.rivals.skill;
    if (in.rivals.skill < 0.0f) throttle *= 1.0f + in.rivals.skill * kRivalThrottle;
    skill_ = std::clamp(skill_, 0.0f, 1.0f);
    throttle = std::clamp(throttle, 0.0f, 1.0f);
}

Mistakes::Began Mistakes::update(DriverDecision& d, const Input& in, Dice& dice, float seconds) {
    spunOut_ = false;
    if (left_ == 0.0f) {
        if (in.often <= 0.0f) return Began::None;  // a mod's rivals make none
        // Ready for one: a chance each frame while steering at speed.
        float every = in.every;
        if (in.forced)
            every = 0.0f;  // worn out: a spin at the first chance
        else if (!in.named)
            every *= kGenericRarer;
        if (in.named && in.playerPlace > 0 && in.playerPlace < in.place) every *= kNamedRarer;
        if (in.named && in.hard) every *= kHardRarer;
        every /= in.often;
        if (std::fabs(d.steering) > kMistakeSteering && in.speed > kMistakeSpeed && dice.roll() * every < seconds) {
            spin_ = dice.roll() < kSpinChance || in.forced;
            left_ = (spin_ ? kSpinTime : kWobbleTime) + kCalm;
            side_ = d.steering > 0.0f ? 1.0f : -1.0f;
            return spin_ ? Began::Spin : Began::Wobble;
        }
        return Began::None;
    }
    left_ = std::max(0.0f, left_ - seconds);
    if (left_ <= kCalm) return Began::None;
    if (spin_) {
        d.steering = side_;
        d.handbrake = 1.0f;
        d.brake = 0.0f;
        if (in.forward < kSpunDown) {
            left_ = kCalm;
            spunOut_ = true;
        }
    } else {
        d.steering = -0.2f * side_;
        d.handbrake = 0.7f;
        d.throttle = 0.7f;
        d.brake = 0.5f;
    }
    return Began::None;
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
    const bool attacking = in.mode == 2;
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
