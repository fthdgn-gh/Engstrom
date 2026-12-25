// The ghosts (docs/port/ghosts.md): sampling, the place at a time, which run
// is the better, the file and the settings.

#include "game/race/ghost_run.h"

#include <cmath>
#include <cstdio>
#include <exception>

namespace {

int failures = 0;
void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
    if (!ok) ++failures;
}
bool near(float a, float b, float by = 0.001f) {
    return std::fabs(a - b) <= by;
}
template <class F>
bool throws(const F& f) {
    try {
        f();
    } catch (const std::exception&) {
        return true;
    }
    return false;
}

core::Mat4 placed(float x, float turn = 0) {
    core::Mat4 m = core::Mat4::identity();
    m.m[0] = m.m[10] = std::cos(turn);
    m.m[2] = std::sin(turn);
    m.m[8] = -std::sin(turn);
    m.m[3] = x;
    return m;
}

game::GhostRun driven() {
    game::GhostRun run;
    run.car = "350z";
    for (int step = 1; step <= 120; ++step) run.sample(float(step) / 60.0f, placed(float(step) * 10.0f, 0.3f), 0.25f);
    return run;
}

} // namespace

int main() {
    game::GhostRun run = driven();
    check(run.samples.size() == 40, "a sample every 0.05 s of the 60 Hz steps");
    check(!game::GhostRun{}.at(1.0f), "no samples: nowhere");
    check(near(run.at(1.0f)->placement.m[3], 600.0f, 0.1f), "between samples: on the way");
    check(near(run.at(-1.0f)->placement.m[3], 10.0f) &&
              near(run.at(99.0f)->placement.m[3], run.samples.back().placement.m[3]),
          "outside the run: its first and last places");
    game::GhostRun jump;
    jump.sample(0.0f, placed(0), 0);
    jump.sample(0.05f, placed(5000), 0);
    check(near(jump.at(0.04f)->placement.m[3], 0), "put back on the road: a jump, not a slide");

    game::GhostRun quick, slow, far, near_;
    quick.completed = slow.completed = true;
    quick.score = -60, slow.score = -70, far.score = 90000, near_.score = 50000;
    check(quick.beats(slow) && !slow.beats(quick) && !quick.beats(quick), "the quicker lap is the better");
    check(slow.beats(far) && !far.beats(slow), "a completed run beats one out of time");
    check(far.beats(near_), "out of time: the one that got further");

    run.completed = true;
    run.score = -2.0f;
    std::vector<uint8_t> file = run.write();
    const game::GhostRun back = game::GhostRun::read(file);
    check(back.car == "350z" && back.completed && back.score == -2.0f && back.samples.size() == 40 &&
              near(back.samples[7].placement.m[3], run.samples[7].placement.m[3]) &&
              near(back.samples[7].placement.m[2], run.samples[7].placement.m[2]) && near(back.samples[7].steer, 0.25f),
          "written and read back");
    check(throws([&] { game::GhostRun::read({file.begin(), file.begin() + 30}); }) &&
              throws([&] { game::GhostRun::read({}); }),
          "a file cut short is refused");
    file[4] = 9;
    check(throws([&] { game::GhostRun::read(file); }), "a later version is refused");

    game::GhostSettings settings;
    check(!settings.on("TimedLap"), "no file: no ghosts");
    game::addGhostSettings(settings, "races = [\"TimedLap\"]\ncolour = [1, 0.5, 0]\nopacity = 0.25\n", "a");
    game::addGhostSettings(settings, "opacity = 0.75\n", "b");
    check(settings.on("timedlap") && !settings.on("Race") && settings.colour[1] == 0.5f && settings.opacity == 0.75f,
          "ghosts.toml: a later file's keys over an earlier one's");
    check(throws([&] { game::addGhostSettings(settings, "opacity = 2\n", "c"); }) &&
              throws([&] { game::addGhostSettings(settings, "races = [\"Race\"]\n", "c"); }),
          "ghosts.toml: wrong values are refused");
    std::printf("%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
