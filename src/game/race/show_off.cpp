#include "game/race/show_off.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace game {

namespace {

// A crash: the car's change of velocity in a frame (cm/s) of at least
// kCrash; the first level it is over picks the move it shows and the combo
// it loses.
struct CrashLevel {
    float over;
    int move;
    int comboLoss;
};
constexpr float kCrash = 1000.0f;
constexpr CrashLevel kCrashLevels[] = {
    {3000.0f, ShowOff::CrashAndBurn, 15}, {2000.0f, ShowOff::MegaWipeout, 10}, {0.0f, ShowOff::Wipeout, 5}};
constexpr float kCrashFrom = 1.0f;  // s of racing before a crash counts

constexpr float kChainTime = 3.0f;    // the pot is safe once this passes without a move
constexpr float kDrainShare = 0.05f;  // of the banked points into the total each frame
constexpr float kComboIdle = 20.0f, kComboDecay = 2.0f, kComboFlash = 2.0f;
constexpr float kBoring = 30.0f;     // the session's donut / high-speed time before they count against
constexpr float kPopupShown = 3.0f;  // seconds a finished popup stays (GUESS)
constexpr size_t kPopups = 8;
constexpr int kLineMove = 339, kLineSpecial = 359, kLineBonusMove = 1912, kLineCrowdPleaser = 370;

// The game's canonical ids (A: reverse donuts apart), for the move history
// the specials match.
int canon(int move) {
    switch (move) {
        case ShowOff::LeftDonut:
        case ShowOff::RightDonut:
        case ShowOff::LeftDonutReverse:
            return 4;
        case ShowOff::RightDonutReverse:
            return 6;
        case ShowOff::Left360:
            return 8;
        case ShowOff::Left180:
            return 10;
        case ShowOff::LeftJTurn:
            return 13;
        default:
            return move;
    }
}

// The specials: four moves (canonical A, 0 any, oldest
// first), points, window (s), combo bonus.
struct Special {
    int moves[4];
    float points, window;
    int bonus;
};
constexpr Special kSpecials[9] = {
    {{0, 7, 4, 7}, 250, 30, 2},      // !! Super Donut !!
    {{0, 10, 6, 13}, 250, 30, 2},    // !! Reverse Super Donut !!
    {{7, 7, 7, 7}, 1000, 20, 6},     // !! Quad Bootleg Turn !!
    {{0, 0, 8, 8}, 1000, 8, 4},      // !! Double 360 !!
    {{0, 0, 10, 13}, 250, 10, 2},    // !! Flip Flop !!
    {{7, 10, 13, 7}, 1500, 10, 4},   // !! Ding Dong !!
    {{15, 15, 15, 15}, 500, 10, 2},  // !! Chain Drift !!
    {{0, 0, 1, 8}, 2500, 4, 4},      // !! Max Speed 360 !!
    {{0, 0, 1, 10}, 1500, 3, 4},     // !! Max Speed 180 !!
};

float length(core::Vec3 v) {
    return std::sqrt(core::dot(v, v));
}
core::Vec3 unit(core::Vec3 v) {
    const float l = length(v);
    return l > 1e-6f ? v * (1.0f / l) : core::Vec3{};
}
// trunc(q x a) == trunc(q x b) in x and z: the game's coarse "same
// direction" (rounded toward zero).
bool same(core::Vec3 a, core::Vec3 b, float q) {
    return std::trunc(q * a.x) == std::trunc(q * b.x) && std::trunc(q * a.z) == std::trunc(q * b.z);
}

// The move groups the zones ask for (canonical B,: every donut
// one, either way round the same).
int group(int move) {
    switch (move) {
        case ShowOff::LeftDonut:
        case ShowOff::RightDonut:
        case ShowOff::LeftDonutReverse:
        case ShowOff::RightDonutReverse:
            return 4;
        case ShowOff::Left360:
            return 8;
        case ShowOff::Left180:
            return 10;
        case ShowOff::LeftJTurn:
            return 13;
        default:
            return move;
    }
}

} // namespace

int ShowOff::zoneMove(const std::string& name) {
    std::string key;
    for (char c : name) key += char(std::tolower(static_cast<unsigned char>(c)));
    if (key == "maxspeed") return HighSpeed;
    if (key == "doughnut") return 4;
    if (key == "uturn") return Bootleg;
    if (key == "m360") return Right360;
    if (key == "m180") return Right180;
    if (key == "jturn") return RightJTurn;
    if (key == "drift") return Drift;
    if (key == "boomerang") return Boomerang;
    return 0;
}

int ShowOff::zoneLabel(int move) {
    switch (move) {
        case HighSpeed:
            return 1562;
        case 4:
            return 1563;
        case Bootleg:
            return 1564;
        case Right360:
            return 1565;
        case Right180:
            return 1566;
        case Boomerang:
            return 1567;
        case RightJTurn:
            return 1568;
        case Drift:
            return 1569;
        default:
            return 0;
    }
}

void ShowOff::onArm() {
    // A move armed: "ohh" (over an idle crowd only).
    if (crowdZone_ >= 0 && crowdZone_ < int(zones_.size()) && zones_[size_t(crowdZone_)].crowd == 0) crowd(1, 0.0f);
}

void ShowOff::onDisarm(bool gaveUp) {
    // Given up (timed out): a laugh (2 s, GUESS); dropped otherwise: back to idle.
    if (gaveUp) {
        crowd(2, 2.0f);
    } else if (crowdZone_ >= 0 && crowdZone_ < int(zones_.size()) && zones_[size_t(crowdZone_)].crowd == 1) {
        crowd(0, 0.0f);
    }
}

void ShowOff::crowd(int state, float seconds) {
    if (crowdZone_ < 0 || crowdZone_ >= int(zones_.size())) return;
    Zone& z = zones_[size_t(crowdZone_)];
    if (z.crowd != state) z.crowdAge = 0.0f;
    z.crowd = state;
    z.crowdTime = seconds;
}

void ShowOff::start(float minutes, float carMultiplier) {
    std::vector<Zone> zones = std::move(zones_);
    for (Zone& z : zones) {
        z.done = z.counted = false;
        z.crowd = 4;  // the start's cheer, 4 s
        z.crowdTime = 4.0f;
        z.crowdAge = 0.0f;
    }
    *this = ShowOff();
    zones_ = std::move(zones);
    running_ = started_ = true;
    timeLeft_ = minutes * 60.0f;
    mult_ = carMultiplier;
}

int ShowOff::openPopup(int line, float points) {
    if (popups_.size() >= kPopups) popups_.erase(popups_.begin());
    Popup p;
    p.line = line;
    p.points = points;
    p.running = true;
    popups_.push_back(p);
    return int(popups_.size()) - 1;
}

void ShowOff::addPoints(float points) {
    // A new pot while the last is still draining: the rest goes in at once.
    if (pot_ == 0.0f && points != 0.0f && draining_ != 0.0f) {
        total_ += draining_;
        draining_ = 0.0f;
    }
    pot_ += points;
}

void ShowOff::award(int move, float base) {
    crowd(3, 2.0f);  // a cheer
    const float points = float(combo_) * mult_ * base;
    addPoints(points);
    const int popup = openPopup(kLineMove + move, points);
    popups_[size_t(popup)].running = false;
    popups_[size_t(popup)].shown = kPopupShown;
    complete(move, points);
}

void ShowOff::complete(int move, float points) {
    // : worth at least 10 points.
    if (points < 10.0f) return;
    chain_ = kChainTime;
    for (size_t i = 0; i + 1 < history_.size(); ++i) {
        history_[i] = history_[i + 1];
        since_[i] = since_[i + 1];
    }
    history_.back() = canon(move);
    since_.back() = 0.0f;
    specials();
    const int g = group(move);
    if (g != 1 && g != 4 && g != 15) zoneCheck(move);  // (the held moves check as they go)
    if (move != lastMove_ && combo_ < kMaxCombo) {
        ++combo_;
        comboFlash_ = kComboFlash;
    }
    lastMove_ = move;
    comboIdle_ = 0.0f;
}

void ShowOff::zoneCheck(int move) {
    // : the zone's move done inside it: combo +5 (the "BONUS MOVE!"
    // popup shows combo x 1000, which is never scored); every zone done:
    // "Crowd Pleaser", combo +25 (its 100000 likewise only shown).
    if (zone_ < 0 || zone_ >= int(zones_.size())) return;
    Zone& z = zones_[size_t(zone_)];
    if (z.done || z.move != group(move)) return;
    z.done = true;
    const int bonus = openPopup(kLineBonusMove, float(combo_) * 1000.0f);
    popups_[size_t(bonus)].running = false;
    popups_[size_t(bonus)].shown = kPopupShown;
    chain_ = kChainTime;
    combo_ = std::min(kMaxCombo, combo_ + 5);
    comboFlash_ = kComboFlash;
    if (!z.crowdCounts || z.counted) return;
    z.counted = true;
    if (std::all_of(zones_.begin(), zones_.end(), [](const Zone& x) { return x.counted; })) {
        const int pleaser = openPopup(kLineCrowdPleaser, 100000.0f);
        popups_[size_t(pleaser)].running = false;
        popups_[size_t(pleaser)].shown = kPopupShown;
        combo_ = kMaxCombo;
    }
}

void ShowOff::specials() {
    // The specials: the last four moves against each special, each slot no
    // older than window x (4 - slot).
    for (int s = 0; s < 9; ++s) {
        const Special& sp = kSpecials[s];
        if (s == specialLatch_) continue;
        bool match = true;
        for (int i = 0; i < 4 && match; ++i) {
            if (sp.moves[i] == 0) continue;
            match = history_[size_t(i)] == sp.moves[i] && since_[size_t(i)] <= sp.window * float(4 - i);
        }
        if (!match) continue;
        const int n = ++specialCount_[size_t(s)];
        const float points = sp.points * float(combo_) * mult_ * (n <= 8 ? 1.0f / float(n) : 0.01f);
        addPoints(points);
        chain_ = kChainTime;
        combo_ = std::min(kMaxCombo, combo_ + sp.bonus);
        comboFlash_ = kComboFlash;
        specialLatch_ = s;
        const int popup = openPopup(kLineSpecial + s + 1, points);
        popups_[size_t(popup)].count = n;
        popups_[size_t(popup)].running = false;
        popups_[size_t(popup)].shown = kPopupShown;
        return;
    }
}

void ShowOff::step(const Input& in, float seconds) {
    if (!running_) return;
    const float dt = seconds;
    timeLeft_ -= dt;
    smoke_ = in.smoking ? 0.5f : std::max(0.0f, smoke_ - dt);  // as the wheel effects keep it
    graceTime_ = std::max(0.0f, graceTime_ - dt);
    zone_ = in.zone;
    crowdZone_ = in.crowdZone;
    for (Zone& z : zones_) {
        z.crowdAge += dt;
        if (z.crowdTime > 0.0f && (z.crowdTime -= dt) <= 0.0f && z.crowd != 0) {
            z.crowd = 0;
            z.crowdAge = 0.0f;
        }
    }
    // The soundtrack's dip: 0.9 in the first 4 s of a cheer (3, 4) or boo
    // (5) of the crowd the car is with, else 1; eased 20 % a step.
    {
        float target = 1.0f;
        if (crowdZone_ >= 0 && crowdZone_ < int(zones_.size())) {
            const Zone& z = zones_[size_t(crowdZone_)];
            if (z.crowdAge < 4.0f && z.crowd >= 3 && z.crowd <= 5) target = 0.9f;
        }
        musicLevel_ = std::clamp(musicLevel_ + (target - musicLevel_) * 0.2f, 0.0f, 1.0f);
    }
    for (float& t : since_) t += dt;

    // A crash: the change of velocity in a frame, cm/s.
    if (hasLast_ && in.raceTime > kCrashFrom && graceTime_ <= 0.0f) {
        const float deltaV = length(in.worldVelocity - lastVelocity_) * 100.0f;
        if (deltaV >= kCrash) {
            for (const CrashLevel& level : kCrashLevels) {
                if (deltaV > level.over) {
                    crash(level.move, level.comboLoss);
                    break;
                }
            }
        }
    }
    lastVelocity_ = in.worldVelocity;
    hasLast_ = true;

    // The detectors, in the game's order.
    highSpeed(in, dt);
    donut(in, LeftDonut, dt);
    donut(in, RightDonut, dt);
    donut(in, LeftDonutReverse, dt);
    donut(in, RightDonutReverse, dt);
    bootleg(in, dt);
    turn360(in, Right360, dt);
    turn360(in, Left360, dt);
    turn180(in, Right180, dt);
    turn180(in, Left180, dt);
    boomerang(in, dt);
    jTurn(in, RightJTurn, dt);
    jTurn(in, LeftJTurn, dt);
    drift(in, false, dt);
    drift(in, true, dt);

    // The chain: banked when it runs out; 5 % of the banked points a frame
    // into the total.
    if (chain_ > 0.0f) {
        chain_ -= dt;
        if (chain_ <= 0.0f) {
            draining_ += pot_;
            pot_ = 0.0f;
        }
    }
    const float drained = draining_ * kDrainShare;
    total_ = std::max(0.0f, total_ + drained);
    draining_ -= drained;

    // The combo falls one every 2 s after 20 s without a move.
    comboFlash_ = std::max(0.0f, comboFlash_ - dt);
    comboIdle_ += dt;
    if (combo_ > 1 && comboIdle_ > kComboIdle) {
        comboDecay_ += dt;
        if (comboDecay_ >= kComboDecay) {
            comboDecay_ = 0.0f;
            --combo_;
            comboFlash_ = 1.0f;
        }
    } else {
        comboDecay_ = 0.0f;
    }

    for (Popup& p : popups_) {
        if (!p.running) p.shown -= dt;
    }
    popups_.erase(
        std::remove_if(popups_.begin(), popups_.end(), [](const Popup& p) { return !p.running && p.shown <= 0.0f; }),
        popups_.end());

    // Time up: what is in the pot is banked.
    if (timeLeft_ <= 0.0f) {
        total_ = std::max(0.0f, total_ + pot_ + draining_);
        pot_ = draining_ = 0.0f;
        running_ = false;
    }
}

void ShowOff::highSpeed(const Input& in, float dt) {
    // : near the top of the revs in top gear, or past 200 km/h.
    Held& h = highSpeed_;
    const float speed = in.localVelocity.z;
    const bool on = (in.rpm > 0.8f * in.topTorqueRpm && speed > 10.0f && in.topGear) || speed > 55.56f;
    if (on) {
        h.time += dt;
        if (h.time < 0.2f) return;
        if (!h.on) {
            h.on = true;
            h.points = 0.0f;
            h.popup = openPopup(kLineMove + HighSpeed, 0.0f);
        }
        highSpeedTime_ += dt;
        if (h.time > 2.5f) zoneCheck(HighSpeed);
        float points = float(combo_) * mult_ * speed * 0.01f;  // a frame's
        const bool boring = highSpeedTime_ > kBoring;
        if (boring) points = -points;
        h.points += points;
        addPoints(points);
        if (h.popup >= 0 && h.popup < int(popups_.size())) {
            popups_[size_t(h.popup)].points = h.points;
            popups_[size_t(h.popup)].boring = boring;
        }
        return;
    }
    if (h.on) {
        if (h.popup >= 0 && h.popup < int(popups_.size())) {
            popups_[size_t(h.popup)].running = false;
            popups_[size_t(h.popup)].shown = kPopupShown;
        }
        complete(HighSpeed, h.points);
    }
    h = Held{};
}

void ShowOff::donut(const Input& in, int move, float dt) {
    // : tyres smoking, slow, spinning one way; reverse donuts in
    // reverse gear.
    Held& h = donuts_[move - LeftDonut];
    const bool reverse = move == LeftDonutReverse || move == RightDonutReverse;
    const float yaw = in.yawRate;
    const bool turning = (move == LeftDonut || move == RightDonutReverse) ? yaw < -0.5f : yaw > 0.5f;
    const bool on = smoke_ > 0.0f && length(in.worldVelocity) < (reverse ? 20.0f : 10.0f) &&
                    (reverse ? in.gear == 0 : in.gear != 0) && turning;
    if (on) {
        h.time += dt;
        if (h.time < 2.0f) return;
        if (!h.on) {
            h.on = true;
            h.points = 1.0f;
            h.popup = openPopup(kLineMove + move, 1.0f);
        }
        donutTime_ += dt;
        if (h.time > 3.0f) zoneCheck(move);
        float points = float(combo_) * dt * h.time * mult_ * 0.5f * 10.0f;
        const bool boring = donutTime_ > kBoring;
        if (boring) points = -points;
        h.points += points;
        addPoints(points);
        if (h.popup >= 0 && h.popup < int(popups_.size())) {
            popups_[size_t(h.popup)].points = h.points;
            popups_[size_t(h.popup)].boring = boring;
        }
        return;
    }
    if (h.on) {
        if (h.popup >= 0 && h.popup < int(popups_.size())) {
            popups_[size_t(h.popup)].running = false;
            popups_[size_t(h.popup)].shown = kPopupShown;
        }
        if (donutTime_ < kBoring) complete(move, h.points);
    }
    h = Held{};
}

void ShowOff::drift(const Input& in, bool nitrous, float dt) {
    //  /: sliding at speed, 5.7 to 45 degrees off the
    // nose; nitrous drift with the nitro firing. A gap of 2 s ends it.
    Held& h = nitrous ? nitrousDrift_ : drift_;
    if (!nitrous && highSpeed_.on) {
        h = Held{};
        return;
    }
    const core::Vec3 v = in.localVelocity;
    const float r = v.z > 0.0f ? std::fabs(v.x) / v.z : 0.0f;
    const bool on = length(in.worldVelocity) > 20.0f && std::fabs(in.yawRate) < 2.0f && !in.handbrake && v.z > 0.0f &&
                    r > 0.1f && std::fabs(v.x) < v.z && in.nitro == nitrous;
    if (on) {
        h.gap = 0.0f;
        h.time += dt;
        h.stopSpeed = length(in.worldVelocity);
        if (h.time < 0.5f) return;
        if (!h.on) {
            h.on = true;
            h.points = nitrous ? 0.0f : 10.0f;
            h.popup = openPopup(kLineMove + (nitrous ? NitrousDrift : Drift), h.points);
            addPoints(h.points);
        }
        if (!nitrous) zoneCheck(Drift);
        const float points = float(combo_) * mult_ * (nitrous ? 25.0f : 5.0f) * r;
        h.points += points;
        addPoints(points);
        if (h.popup >= 0 && h.popup < int(popups_.size())) popups_[size_t(h.popup)].points = h.points;
        return;
    }
    if (!h.on) {
        h = Held{};
        return;
    }
    h.gap += dt;
    if (h.gap < 2.0f) return;
    // Over: a drift that ended slow is not a move (its points stay in the pot).
    if (h.popup >= 0 && h.popup < int(popups_.size())) {
        popups_[size_t(h.popup)].running = false;
        popups_[size_t(h.popup)].shown = kPopupShown;
    }
    complete(nitrous ? NitrousDrift : Drift, !nitrous && h.stopSpeed < 15.0f ? 0.0f : h.points);
    h = Held{};
}

void ShowOff::bootleg(const Input& in, float dt) {
    // : the handbrake turn that sends the car back the way it came.
    Armed& a = bootleg_;
    const float yaw = std::fabs(in.yawRate);
    const float speed = length(in.worldVelocity);
    if (!a.armed) {
        if (yaw < 0.5f && std::fabs(in.steering) > 0.2f && speed > 1.0f) {
            a = Armed{};
            a.armed = true;
            onArm();
            a.start = unit(in.worldVelocity);
        }
        return;
    }
    a.time += dt;
    a.maxYaw = std::max(a.maxYaw, yaw);
    a.handbrake = a.handbrake || in.handbrake;
    if (in.localVelocity.z < -4.0f || (speed < 1.0f && in.throttle < 0.5f) || (yaw < 0.2f && a.maxYaw < 2.8f) ||
        a.time > 3.0f) {
        onDisarm(a.time > 3.0f);
        a = Armed{};
        return;
    }
    if (a.handbrake && a.maxYaw > 2.8f && same(a.start * 5.0f, unit(in.worldVelocity) * -5.0f, 1.0f)) {
        a = Armed{};
        award(Bootleg, 75.0f);
    }
}

void ShowOff::turn360(const Input& in, int move, float dt) {
    //  /: a full turn at speed, through reverse, the
    // handbrake on, back to the heading it started on.
    Armed& a = turn360_[move == Right360 ? 0 : 1];
    const bool right = move == Right360;
    const float speed = length(in.worldVelocity);
    if (!a.armed) {
        if (std::fabs(in.yawRate) < 0.5f && std::fabs(in.steering) > 0.2f && in.localVelocity.z > 20.0f) {
            a = Armed{};
            a.armed = true;
            onArm();
            a.start = unit(core::Vec3{in.forward.x, 0, in.forward.z});
        }
        return;
    }
    a.time += dt;
    a.maxYaw = std::max(a.maxYaw, in.yawRate);
    a.minYaw = std::min(a.minYaw, in.yawRate);
    a.handbrake = a.handbrake || in.handbrake;
    a.backwards = a.backwards || in.localVelocity.z < -2.0f;
    if (speed < 2.0f || (!a.backwards && std::fabs(in.yawRate) < 0.5f && a.time > 0.5f) || a.time > 4.0f) {
        onDisarm(a.time > 4.0f);
        a = Armed{};
        return;
    }
    const bool oneWay = right ? a.minYaw > -1.0f : a.maxYaw < 1.0f;
    const core::Vec3 heading = unit(core::Vec3{in.forward.x, 0, in.forward.z});
    if (a.time >= 1.0f && a.backwards && a.handbrake && oneWay && std::fabs(in.yawRate) < 1.5f &&
        in.localVelocity.z > 10.0f && same(a.start, heading, 2.0f)) {
        a = Armed{};
        award(move, 500.0f);
    }
}

void ShowOff::turn180(const Input& in, int move, float dt) {
    //  /: spun round at speed, now reversing fast.
    Armed& a = turn180_[move == Right180 ? 0 : 1];
    const bool right = move == Right180;
    const float speed = length(in.worldVelocity);
    if (!a.armed) {
        if (std::fabs(in.yawRate) < 0.5f && std::fabs(in.steering) > 0.2f && in.localVelocity.z > 10.0f) {
            a = Armed{};
            a.armed = true;
            onArm();
            a.start = unit(in.localVelocity);
        }
        return;
    }
    a.time += dt;
    a.maxYaw = std::max(a.maxYaw, in.yawRate);
    a.minYaw = std::min(a.minYaw, in.yawRate);
    a.handbrake = a.handbrake || in.handbrake;
    const float peak = right ? a.maxYaw : -a.minYaw;
    if (speed < 1.0f || (std::fabs(in.yawRate) < 0.2f && peak < 1.8f) || a.time > 2.5f) {
        onDisarm(a.time > 2.5f);
        a = Armed{};
        return;
    }
    if (std::fabs(in.yawRate) < 0.5f && in.gear == 0 && in.localVelocity.z < -10.0f && a.handbrake && peak > 1.8f &&
        same(a.start * 10.0f, unit(in.localVelocity) * -10.0f, 1.0f)) {
        a = Armed{};
        award(move, 200.0f);
    }
}

void ShowOff::boomerang(const Input& in, float dt) {
    // : a 360 swinging both ways.
    Armed& a = boomerang_;
    const float speed = length(in.worldVelocity);
    if (!a.armed) {
        if (std::fabs(in.yawRate) < 0.5f && std::fabs(in.steering) > 0.2f && in.localVelocity.z > 20.0f) {
            a = Armed{};
            a.armed = true;
            onArm();
            a.start = unit(core::Vec3{in.forward.x, 0, in.forward.z});
        }
        return;
    }
    a.time += dt;
    a.maxYaw = std::max(a.maxYaw, in.yawRate);
    a.minYaw = std::min(a.minYaw, in.yawRate);
    a.handbrake = a.handbrake || in.handbrake;
    a.backwards = a.backwards || in.localVelocity.z < -2.0f;
    if (speed < 2.0f || in.gear == 0 || (!a.backwards && std::fabs(in.yawRate) < 0.5f && a.time > 0.5f) ||
        a.time > 4.0f) {
        onDisarm(a.time > 4.0f);
        a = Armed{};
        return;
    }
    const core::Vec3 heading = unit(core::Vec3{in.forward.x, 0, in.forward.z});
    if (a.time >= 1.0f && a.backwards && a.handbrake && a.minYaw < -2.0f && a.maxYaw > 2.0f &&
        std::fabs(in.yawRate) < 1.5f && in.localVelocity.z > 10.0f && same(a.start, heading, 2.0f)) {
        a = Armed{};
        award(Boomerang, 300.0f);
    }
}

void ShowOff::jTurn(const Input& in, int move, float dt) {
    //  /: reversing fast, swung round to go forwards.
    Armed& a = jTurn_[move == RightJTurn ? 0 : 1];
    const bool right = move == RightJTurn;
    const float speed = length(in.worldVelocity);
    if (!a.armed) {
        if (std::fabs(in.yawRate) < 0.5f && std::fabs(in.steering) > 0.2f && in.localVelocity.z < -10.0f &&
            !boomerang_.armed) {
            a = Armed{};
            a.armed = true;
            onArm();
            a.start = unit(in.localVelocity);
        }
        return;
    }
    a.time += dt;
    a.maxYaw = std::max(a.maxYaw, in.yawRate);
    a.minYaw = std::min(a.minYaw, in.yawRate);
    const float peak = right ? a.maxYaw : -a.minYaw;
    if (speed < 1.0f || (std::fabs(in.yawRate) < 0.2f && peak < 1.0f) || a.time > 4.5f) {
        onDisarm(a.time > 4.5f);
        a = Armed{};
        return;
    }
    if (std::fabs(in.yawRate) < 0.5f && in.localVelocity.z > 10.0f && peak > 1.0f &&
        same(a.start * 10.0f, unit(in.localVelocity) * -10.0f, 1.0f)) {
        a = Armed{};
        award(move, 150.0f);
    }
}

void ShowOff::clearMoves() {
    popups_.clear();
    history_ = {};
    since_ = {};
    highSpeed_ = drift_ = nitrousDrift_ = Held{};
    for (Held& d : donuts_) d = Held{};
    bootleg_ = boomerang_ = Armed{};
    for (Armed& a : turn360_) a = Armed{};
    for (Armed& a : turn180_) a = Armed{};
    for (Armed& a : jTurn_) a = Armed{};
}

void ShowOff::crash(int move, int comboLoss) {
    const int before = combo_;
    combo_ = std::max(1, combo_ - comboLoss);
    if (combo_ != before) comboFlash_ = kComboFlash;  // the drop flashes the combo, silently
    pot_ = 0.0f;
    chain_ = 0.0f;
    clearMoves();
    const int popup = openPopup(kLineMove + move, 0.0f);
    popups_[size_t(popup)].running = false;
    popups_[size_t(popup)].shown = 2.5f;
    graceTime_ = 0.25f;  // (GUESS: how long the grace lasts is not decoded)
    crowd(5, 6.0f);      // booing
}

} // namespace game
