// Tests for the replay files' keyframes (game::sampleReplay,
// docs/formats/replays.md "Playing a replay"): no game files needed.

#include "game/race/replay_file.h"

#include <cmath>
#include <cstdio>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

bool near(float a, float b) {
    return std::fabs(a - b) < 1e-3f;
}

game::ReplayKey key(float time, float x, int gear, float wheel) {
    game::ReplayKey k;
    k.time = time;
    k.position = {x, 0, 0};
    k.gear = gear;
    k.wheelSpin = {wheel, wheel, wheel, wheel};
    k.rpm = 1000.0f * time;
    return k;
}

} // namespace

int main() {
    game::ReplayFile f;
    f.keys.push_back({key(0.0f, 0, 2, 0), key(1.0f, 10, 2, 8), key(2.0f, 20, 3, 4), key(3.0f, 30, 3, 20)});
    game::ReplayKey k;
    check(game::sampleReplay(f, 0, 1.5f, k) && near(k.position.x, 15.0f), "a straight run: the curve's midpoint");
    check(near(k.rpm, 1500.0f), "engine speed blends linearly");
    check(k.gear == 3, "gear: the later key's from halfway");
    game::sampleReplay(f, 0, 1.25f, k);
    check(k.gear == 2, "gear: the earlier key's before halfway");
    check(k.wheelSpin[0] == 7.0f, "wheel spin blends (7 rad/s)");
    game::sampleReplay(f, 0, 1.75f, k);
    check(k.wheelSpin[0] == 5.0f, "wheel spin of 5 rad/s stays");
    game::sampleReplay(f, 0, 1.9f, k);
    check(k.wheelSpin[0] == 0.0f, "wheel spin between -5 and 5: 0");
    game::sampleReplay(f, 0, 0.5f, k);
    check(near(k.position.x, 5.0f), "the first span: a straight line");
    check(game::sampleReplay(f, 0, -1.0f, k) && k.position.x == 0.0f, "before the first key: the first key");
    check(game::sampleReplay(f, 0, 9.0f, k) && k.position.x == 30.0f, "past the last key: the last key");
    check(!game::sampleReplay(f, 1, 1.0f, k), "no such car");
    return failures == 0 ? 0 : 1;
}
