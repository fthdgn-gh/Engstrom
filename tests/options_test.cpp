// Tests for game::Options (docs/formats/front-end.md, "Options"): the
// settings file read over the defaults and written back, and the game's
// reg.cf1.

#include "game/options/options.h"
#include "core/byte_reader.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

std::string regCf1(const uint32_t values[7]) {
    uint32_t d[19] = {0x10000, 0};
    for (int i = 0; i < 7; ++i) {
        d[2 + i] = values[i];
        d[1] += values[i];
    }
    std::string out(sizeof d, '\0');
    std::memcpy(out.data(), d, sizeof d);
    return out;
}

uint32_t bits(float f) {
    uint32_t u = 0;
    std::memcpy(&u, &f, 4);
    return u;
}

} // namespace

int main() {
    const game::Options defaults;
    check(defaults.music == 0.9f && defaults.sfx == 0.75f && defaults.speech == 1.0f && defaults.autoGears &&
              defaults.trackMap && !defaults.kph && defaults.aiDifficulty == 0 && defaults.reflections == 2 &&
              !defaults.useWheel && defaults.speedDependentSteering && defaults.voiceInput == "none",
          "the game's defaults");

    // A file sets what it names; the rest stays as the defaults.
    game::Options o = game::parseOptions(
        "[audio]\nmusic = 0.5\n[game]\nkph = true\nai-difficulty = 1\n[graphics]\nreflections = 9\n"
        "[other]\nx = 1\n",
        "test");
    check(o.music == 0.5f && o.sfx == 0.75f && o.kph && o.aiDifficulty == 1 && o.reflections == 3,
          "a file over the defaults; values held to their range; unknown sections skipped");

    // Written and read back: the same options.
    o.voiceOutput = "Speakers \"Front\"";
    o.brightness = 0.25f;
    o.motionBlur = false;
    o.controlsPreset = "modern";
    o.sideGlow = false;
    o.touchKeys = false;
    o.touchSteering = "pad";
    o.touchStyle = "tuner";
    const game::Options again = game::parseOptions(game::writeOptions(o), "written");
    check(again.music == o.music && again.kph == o.kph && again.reflections == o.reflections &&
              again.voiceOutput == o.voiceOutput && again.brightness == o.brightness && !again.motionBlur &&
              again.controlsPreset == "modern" && !again.sideGlow && !again.touchKeys && again.touchSteering == "pad" &&
              again.touchStyle == "tuner",
          "written and read back");

    bool threw = false;
    try {
        game::parseOptions("[audio\n", "bad");
    } catch (const core::ParseError&) {
        threw = true;
    }
    check(threw, "a malformed file is an error");

    // reg.cf1: shadows, reflections, detail, blur, glow, dof, brightness.
    const uint32_t tier4[7] = {2, 2, bits(0.99f), 1, 1, 1, bits(0.5f)};
    game::Options g;
    g.shadows = false;
    check(game::applyGameGraphics(regCf1(tier4), g) && g.shadows && g.reflections == 2 &&
              std::fabs(g.trackDetail - 0.99f) < 1e-6f && g.motionBlur && g.lightFlares && g.depthOfField &&
              g.brightness == 0.5f,
          "reg.cf1: the game's graphics");
    std::string broken = regCf1(tier4);
    broken[8] = 1;  // the checksum no longer matches
    game::Options h;
    check(!game::applyGameGraphics(broken, h) && h.reflections == 2, "reg.cf1: a bad checksum is ignored");

    // A profile's settings.dat: the fields at their offsets.
    std::vector<uint8_t> dat(0x30d, 0);
    const auto put = [&](size_t at, uint32_t v) { std::memcpy(dat.data() + at, &v, 4); };
    put(0x000, bits(0.25f));  // MUSIC
    put(0x030, 0);            // AUTO-GEARS off
    put(0x040, 0);            // UNITS: KPH
    put(0x225, 1);            // speed dependent steering unticked
    put(0x23d, bits(0.75f));  // STEERING SENSITIVITY
    put(0x289, 1);            // A.I. DIFFICULTY: HARD
    std::memcpy(dat.data() + 0x28d, "none", 4);
    game::Options s;
    check(game::applyGameSettings(dat, s) && s.music == 0.25f && !s.autoGears && s.kph && !s.speedDependentSteering &&
              s.steeringSensitivity == 0.75f && s.aiDifficulty == 1 && s.voiceInput == "none",
          "settings.dat: the game's options");
    game::Options t;
    check(!game::applyGameSettings(std::vector<uint8_t>(16), t) && t.music == 0.9f, "settings.dat: too short, ignored");
    // ... and written back: the same fields where they were read, the rest kept.
    game::Options w;
    w.music = 0.5f;
    w.autoGears = false;
    w.kph = true;
    w.aiDifficulty = 1;
    w.speedDependentSteering = false;
    w.voiceInput = "Mic";
    std::vector<uint8_t> back = dat;
    back[0x100] = 0x7e;  // a byte no option is written to (the GameSpy e-mail)
    game::Options r;
    check(game::storeGameSettings(w, back) && game::applyGameSettings(back, r) && r.music == 0.5f && !r.autoGears &&
              r.kph && r.aiDifficulty == 1 && !r.speedDependentSteering && r.voiceInput == "Mic" &&
              r.voiceOutput == "none" && back[0x100] == 0x7e,
          "settings.dat written back: the options in, the rest kept");
    // Split screen's player 2: their own AUTO-GEARS and force feedback, beside player 1's.
    std::vector<uint8_t> two(0x30d, 0);
    two[0x030] = 1;  // player 1 AUTO-GEARS on
    game::Options p2;
    p2.secondAutoGears = false;
    p2.secondForceFeedback = false;
    p2.secondForceFeedbackStrength = 0.25f;
    game::Options q2;
    check(game::storeGameSettings(p2, two) && two[0x034] == 0 && two[0x030] == 1 && game::applyGameSettings(two, q2) &&
              !q2.secondAutoGears && q2.autoGears && !q2.secondForceFeedback && q2.secondForceFeedbackStrength == 0.25f,
          "settings.dat: player 2's AUTO-GEARS and force feedback at 0x034, 0x221, 0x231");
    const game::Options parsed = game::parseOptions(game::writeOptions(p2), "test", game::Options{});
    check(!parsed.secondAutoGears && !parsed.secondForceFeedback && parsed.secondForceFeedbackStrength == 0.25f,
          "settings.toml: player 2's options round trip");
    std::vector<uint8_t> same = back;
    check(game::storeGameSettings(r, same) && same == back, "settings.dat: the same options change no byte");
    // A settings file read over the platform's defaults (config/defaults/):
    // what it leaves out keeps the platform's value, what it has wins.
    game::Options platform;
    platform.controlsPreset = platform.secondControlsPreset = "switch";
    const game::Options older = game::parseOptions("[controls]\npreset = \"modern\"\n", "test", platform);
    check(older.controlsPreset == "modern" && older.secondControlsPreset == "switch",
          "settings.toml: an older file without player 2's preset keeps the platform's");

    std::printf("%s (%d failure(s))\n", failures ? "FAILED" : "passed", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
