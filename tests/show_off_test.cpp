// Tests for game::ShowOff's crashes (docs/formats/game-modes.md, "Show
// Off"): a change of velocity in one step of 1000 cm/s or more is a crash;
// over 3000 a Crash and Burn (combo -15), over 2000 a Mega Wipeout (-10),
// else a Wipeout (-5). A crash empties the pot, puts its name on screen and
// starts a short grace; none counts in the first second of the race.

#include "game/race/show_off.h"

#include <algorithm>
#include <cstdio>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

constexpr float kStep = 1.0f / 60.0f;
constexpr int kMoveLine = 339;  // english.txt: a move's name is 339 + its id

game::ShowOff::Input cruising(float raceTime, float speed) {
    game::ShowOff::Input in;
    in.localVelocity = {0, 0, speed};
    in.worldVelocity = {0, 0, speed};
    in.forward = {0, 0, 1};
    in.throttle = 0.5f;
    in.gear = 3;
    in.raceTime = raceTime;
    return in;
}

// Cruises 2 s at 30 m/s, then loses `drop` m/s in one step. Returns the
// popup line the crash showed (0: none) and the combo before and after.
struct Outcome {
    int line = 0;
    int comboBefore = 0, comboAfter = 0;
    bool flashing = false;  // the combo readout flashing after the step
};
Outcome crash(float drop, float startTime = 2.0f) {
    game::ShowOff s;
    s.start(3.0f, 1.0f);
    float t = 0.0f;
    const float speed = 30.0f;
    while (t < startTime) {
        s.step(cruising(t, speed), kStep);
        t += kStep;
    }
    Outcome o;
    o.comboBefore = s.combo();
    const size_t before = s.popups().size();
    s.step(cruising(t, speed - drop), kStep);
    o.comboAfter = s.combo();
    o.flashing = s.comboFlash();
    for (size_t i = before > 0 ? before - 1 : 0; i < s.popups().size(); ++i) {
        const int line = s.popups()[i].line;
        if (line >= kMoveLine + game::ShowOff::Wipeout && line <= kMoveLine + game::ShowOff::CrashAndBurn)
            o.line = line;
    }
    return o;
}

} // namespace

int main() {
    check(crash(9.0f).line == 0, "900 cm/s in a step: no crash");
    check(crash(15.0f).line == kMoveLine + game::ShowOff::Wipeout, "1500 cm/s: Wipeout");
    check(crash(25.0f).line == kMoveLine + game::ShowOff::MegaWipeout, "2500 cm/s: Mega Wipeout");
    check(crash(29.0f).line == kMoveLine + game::ShowOff::MegaWipeout, "2900 cm/s: still Mega Wipeout");
    check(crash(35.0f).line == kMoveLine + game::ShowOff::CrashAndBurn, "3500 cm/s: Crash and Burn");
    check(crash(25.0f, 0.5f).line == 0, "no crash in the race's first second");
    const Outcome o = crash(35.0f);
    check(o.comboAfter == std::max(1, o.comboBefore - 15), "Crash and Burn: combo -15, at least 1");
    check(o.flashing == (o.comboAfter != o.comboBefore), "a crash flashes the combo when it changes it");

    // The grace: a second crash right after the first does not count.
    {
        game::ShowOff s;
        s.start(3.0f, 1.0f);
        float t = 0.0f;
        while (t < 2.0f) {
            s.step(cruising(t, 30.0f), kStep);
            t += kStep;
        }
        s.step(cruising(t, 15.0f), kStep);  // a Wipeout
        t += kStep;
        size_t crashes = 0;
        s.step(cruising(t, 0.0f), kStep);  // another 1500 cm/s, inside the grace
        for (const auto& p : s.popups())
            if (p.line >= kMoveLine + game::ShowOff::Wipeout && p.line <= kMoveLine + game::ShowOff::CrashAndBurn)
                ++crashes;
        check(crashes == 1, "a crash within the grace after another does not count");
    }

    // The car multiplier: value x 0.00005 within 1..3, x (1 - body damage), at least 0.3.
    check(game::ShowOff::carMultiplier(40000) == 2.0f, "value 40000: x2");
    check(game::ShowOff::carMultiplier(10000) == 1.0f, "value 10000: at least x1");
    check(game::ShowOff::carMultiplier(90000) == 3.0f, "value 90000: at most x3");
    check(game::ShowOff::carMultiplier(40000, 0.25f) == 1.5f, "a quarter body damage: x2 becomes x1.5");
    check(game::ShowOff::carMultiplier(10000, 0.9f) == 0.3f, "heavy damage: no lower than x0.3");
    return failures == 0 ? 0 : 1;
}
