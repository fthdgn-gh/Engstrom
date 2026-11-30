#include "game/race/crew_speech.h"

#include "core/config_file.h"
#include "core/game_files.h"
#include "core/log.h"

#include <exception>

namespace game {

namespace {

constexpr float kCooldown = 2.0f;     // after a line
constexpr float kNitroWait = 5.0f;    // between "nitro" lines
constexpr float kRepeatWait = 20.0f;  // between spin, blocked, tailgated and player-spin lines

} // namespace

CrewSpeech::Lines CrewSpeech::loadLines() {
    Lines l;
    const auto data = core::GameFiles::readConfig("speech.toml");
    if (!data) return l;
    try {
        const toml::table t = core::parseConfig({data->begin(), data->end()}, "speech.toml");
        const auto one = [&](const char* table, const char* key, int& out) {
            if (auto v = t[table][key].value<int64_t>()) out = int(*v);
        };
        const auto list = [&](const char* table, const char* key, auto& out) {
            if (const toml::array* a = t[table][key].as_array()) {
                for (size_t i = 0; i < out.size() && i < a->size(); ++i) {
                    if (auto v = (*a)[i].value<int64_t>()) out[i] = int(*v);
                }
            }
        };
        one("bank", "leader-lines", l.leaderLines);
        one("bank", "mate-base", l.mateBase);
        one("bank", "mate-lines", l.mateLines);
        list("mate", "place-gained", l.placeGained);
        list("mate", "place-lost", l.placeLost);
        one("mate", "place-other", l.placeOther);
        one("mate", "place-last", l.placeLast);
        one("mate", "passed-player", l.passedPlayer);
        one("mate", "attacking", l.attacking);
        one("mate", "easing-off", l.easingOff);
        list("mate", "steady", l.steady);
        one("mate", "new-lap", l.newLap);
        one("mate", "finished-first", l.finishedFirst);
        one("mate", "finished", l.finished);
        one("mate", "nitro", l.nitro);
        one("mate", "out-of-nitro", l.outOfNitro);
        one("mate", "spun", l.spun);
        one("mate", "blocked", l.blocked);
        one("mate", "tailgated", l.tailgated);
        list("mate", "car-knock", l.carKnock);
        list("mate", "wall-knock", l.wallKnock);
        one("mate", "player-spun", l.playerSpun);
        one("mate", "steering", l.steering);
        list("rival", "passed-player", l.rivalPassedPlayer);
        list("rival", "passed-by-player", l.rivalPassedByPlayer);
        list("rival", "finished-ahead", l.rivalFinishedAhead);
        list("rival", "finished-behind", l.rivalFinishedBehind);
    } catch (const std::exception& e) {
        core::logWarning(e.what());
    }
    return l;
}

CrewSpeech::CrewSpeech(const std::vector<Mate>& mates, int rivalCrew, uint32_t seed)
    : CrewSpeech(mates, rivalCrew, seed, Lines()) {}

CrewSpeech::CrewSpeech(const std::vector<Mate>& mates, int rivalCrew, uint32_t seed, const Lines& lines)
    : lines_(lines), rivalCrew_(rivalCrew), random_(seed) {
    for (const Mate& m : mates) {
        Speaker s;
        s.voice = m.voice;
        s.lastMode = m.mode;
        mates_.push_back(s);
    }
}

int CrewSpeech::tick(float dt, std::vector<Car>& mates, const Car& rival, const Player& player) {
    // The rival first, then the mates; the first line speaks and the later
    // speakers are not asked this frame.
    if (rivalCrew_ > 0) {
        const int line = pickRival(rival_, rival, player, dt);
        if (line >= 0) return (rivalCrew_ - 1) * lines_.leaderLines + line;
    }
    for (size_t i = 0; i < mates_.size() && i < mates.size(); ++i) {
        const int line = pickMate(mates_[i], mates[i], player, dt);
        if (line >= 0) return lines_.mateBase + lines_.mateLines * mates_[i].voice + line;
    }
    return -1;
}

int CrewSpeech::pickMate(Speaker& s, Car& car, const Player& player, float dt) {
    // docs/formats/audio-banks.md, "Race speech": the checks in order; a
    // firing check sets the 2 s cooldown, so the first wins, but for the
    // three that set none (passing the player, out of nitro) or ignore it
    // (the steering).
    if (s.done) return -1;
    int line = -1;
    const int entryPlace = s.lastPlace;
    const auto ready = [&] { return s.cooldown < 0.0f; };
    // 1. The driver mode changed (the first change swallowed).
    if (car.mode != s.lastMode && ready()) {
        if (s.swallow) {
            s.swallow = false;
        } else {
            line = car.mode == 2     ? lines_.attacking
                   : car.mode == 0   ? lines_.easingOff
                   : draw(1) == 0    ? lines_.steady[0]
                   : s.lastMode == 0 ? lines_.steady[1]
                                     : lines_.steady[2];
            s.cooldown = kCooldown;
            car.popup = true;
        }
        s.lastMode = car.mode;
    }
    // 2. The place changed, after the start.
    if (car.place != s.lastPlace && car.lapsStarted != 0 && ready()) {
        const bool gained = s.lastPlace < 0 || car.place == 1 || car.place < s.lastPlace;
        if (gained && player.known && s.passArmed && car.playerBehind) {
            // Passed the player: no cooldown, the place not kept.
            line = lines_.passedPlayer;
            car.popup = true;
            s.passArmed = false;
        } else {
            const int p = car.place;
            line = gained ? (p >= 1 && p <= 5 ? lines_.placeGained[size_t(p - 1)] : lines_.placeOther)
                          : (p >= 2 && p <= 5 ? lines_.placeLost[size_t(p - 2)] : lines_.placeOther);
            if (p == carCount) line = lines_.placeLast;  // now last
            s.lastPlace = p;
            s.passArmed = true;
            car.popup = true;
            s.cooldown = kCooldown;
        }
    }
    // 3. A lap started, or the finish.
    if (car.lapsStarted != s.lastLaps && ready()) {
        if (car.finished) {
            line = car.place == 1 ? lines_.finishedFirst : lines_.finished;
            s.done = true;
        } else if (car.lapsStarted > 1) {
            line = lines_.newLap;
        }
        s.lastLaps = car.lapsStarted;
        s.lastPlace = entryPlace;
        s.cooldown = kCooldown;
    }
    // 4. The nitro button.
    if (car.nitroButton && s.nitroTimer < 0.0f && ready()) {
        line = lines_.nitro;
        s.nitroTimer = kNitroWait;
        s.lastPlace = entryPlace;
        s.cooldown = kCooldown;
    }
    // 5. Out of nitro, once (no cooldown).
    if (car.nitroFitted && car.nitroLeft == 0.0f && !s.outOfNitro && ready()) {
        line = lines_.outOfNitro;
        s.outOfNitro = true;
    }
    // 6. Spun or the wrong way.
    if (car.spun && s.spinTimer < 0.0f && ready()) {
        line = lines_.spun;
        car.easeOff = true;
        car.popup = true;
        s.spinTimer = kRepeatWait;
        s.cooldown = kCooldown;
    }
    // 7. Blocked.
    if (car.blocked > 0.5f && s.blockedTimer < 0.0f && ready()) {
        line = lines_.blocked;
        car.popup = true;
        s.blockedTimer = kRepeatWait;
        s.cooldown = kCooldown;
    }
    // 8. Tailgated, or the meter over 1.9.
    if ((car.tailgated > 2.0f || car.meter > 1.9f) && s.tailgateTimer < 0.0f && ready()) {
        line = lines_.tailgated;
        car.popup = true;
        s.tailgateTimer = kRepeatWait;
        s.cooldown = kCooldown;
    }
    // 9-10. A contact with a car, with a wall: soft, hard.
    for (int mark = 1; mark <= 2; ++mark) {
        if (car.carMark == mark && ready()) {
            line = lines_.carKnock[size_t(mark - 1)];
            car.carMark = 0;
            car.popup = true;
            s.cooldown = kCooldown;
        }
    }
    for (int mark = 1; mark <= 2; ++mark) {
        if (car.wallMark == mark && ready()) {
            line = lines_.wallKnock[size_t(mark - 1)];
            car.wallMark = 0;
            car.popup = true;
            s.cooldown = kCooldown;
        }
    }
    // 11. The player spun.
    if (player.known && player.spun && s.playerSpinTimer < 0.0f && ready()) {
        line = lines_.playerSpun;
        s.playerSpinTimer = kRepeatWait;
        s.cooldown = kCooldown;
    }
    // 12. The steering damaged, once, whatever the cooldown.
    if (car.steeringDamaged && !s.steeringGiven) {
        line = lines_.steering;
        s.steeringGiven = true;
        s.cooldown = kCooldown;
    }
    s.cooldown -= dt;
    s.nitroTimer -= dt;
    s.spinTimer -= dt;
    s.blockedTimer -= dt;
    s.tailgateTimer -= dt;
    s.playerSpinTimer -= dt;
    return line;
}

int CrewSpeech::pickRival(Speaker& s, const Car& car, const Player& player, float dt) {
    if (car.lapsStarted == 0) return -1;
    int line = -1;
    // 1. Its place changed (the first change swallowed): a taunt when it
    // passed the player or the player passed it.
    if (car.place != s.lastPlace && s.cooldown < 0.0f) {
        s.lastPlace = car.place;
        if (s.swallow) {
            s.swallow = false;
        } else if (player.known && car.playerBehind) {
            line = lines_.rivalPassedPlayer[size_t(draw(3))];
            s.cooldown = kCooldown;
        } else if (player.known && car.playerAhead) {
            line = lines_.rivalPassedByPlayer[size_t(draw(3))];
            s.cooldown = kCooldown;
        }
    }
    // 2. It finished, once, whatever the cooldown.
    if (car.finished && !s.done) {
        s.done = true;
        const bool beat = player.known && car.place < player.place;
        line = beat ? lines_.rivalFinishedAhead[draw(1) ? 0 : 1] : lines_.rivalFinishedBehind[draw(1) ? 0 : 1];
    }
    s.cooldown -= dt;
    return line;
}

} // namespace game
