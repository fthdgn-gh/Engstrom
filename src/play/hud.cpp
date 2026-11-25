#include "play/hud.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace play {

namespace {

constexpr float kWhite[4] = {1, 1, 1, 1};
constexpr float kDim[4] = {0.75f, 0.78f, 0.82f, 1};
constexpr float kAmber[4] = {1.0f, 0.72f, 0.2f, 1};
constexpr float kRed[4] = {1.0f, 0.25f, 0.2f, 1};
constexpr float kGreen[4] = {0.35f, 1.0f, 0.45f, 1};
constexpr float kBackdrop[4] = {0, 0, 0, 0.45f};

std::string clock(float seconds) {
    if (seconds < 0) return "-:--.--";
    const int centi = int(std::lround(seconds * 100.0f));
    char buf[32];
    std::snprintf(buf, sizeof buf, "%d:%02d.%02d", centi / 6000, centi / 100 % 60, centi % 100);
    return buf;
}

std::string ordinal(int n) {
    const int tens = n % 100;
    const char* suffix = (tens >= 11 && tens <= 13) ? "TH"
                         : n % 10 == 1              ? "ST"
                         : n % 10 == 2              ? "ND"
                         : n % 10 == 3              ? "RD"
                                                    : "TH";
    return std::to_string(n) + suffix;
}

} // namespace

void Hud::draw(gfx::Device& device, const game::RaceSession& session, bool recording, bool replaying) {
    const int player = session.playerIndex();
    if (player < 0) return;
    const game::RaceSession::Car& me = session.car(player);
    const physics::Vehicle& car = *me.vehicle;
    const float width = 720.0f * device.frameAspect();
    const bool race = !(session.carCount() < 2 && session.laps() > 100);  // free driving has no laps
    const float time = session.raceTime();

    // Top left: lap of the total, time, position.
    if (race) {
        const int lap = std::min(me.lap + 1, session.laps());
        const std::string lines[] = {
            "LAP  " + std::to_string(lap) + "/" + std::to_string(session.laps()),
            "TIME " + clock(me.finished ? me.finishTime : time),
            "POS  " + std::to_string(session.position(player)) + "/" + std::to_string(session.carCount()),
        };
        // The game's lap times (0 for none yet).
        const auto lapClock = [&](float t) { return t > 0.0f ? clock(t) : clock(-1.0f); };
        const std::string laps = "LAST " + lapClock(me.race.lastLap()) + "  BEST " + lapClock(me.race.bestLap());
        const bool showLaps = session.laps() > 1;
        font_.rect(device, 12, 12,
                   std::max(PixelFont::width(lines[1], 21), showLaps ? PixelFont::width(laps, 14) : 0) + 24,
                   showLaps ? 132.0f : 108.0f, kBackdrop);
        for (int i = 0; i < 3; ++i) font_.draw(device, lines[i], 24, 24 + 30.0f * float(i), 21, kWhite);
        if (showLaps) font_.draw(device, laps, 24, 114, 14, kDim);
    }

    // Bottom right: speed and gear.
    const std::string speed = std::to_string(int(std::lround(std::fabs(car.forwardSpeed()) * 3.6f)));
    const int g = car.gear();
    const std::string gear = "GEAR " + (g == 0 ? std::string("R") : g == 1 ? std::string("N") : std::to_string(g - 1));
    const float speedWidth = PixelFont::width(speed, 49);
    const float panel = std::max(speedWidth, PixelFont::width("KM/H  " + gear, 14)) + 24;
    font_.rect(device, width - panel - 12, 720 - 98, panel, 86, kBackdrop);
    font_.draw(device, speed, width - 24 - speedWidth, 720 - 86, 49, kWhite);
    font_.draw(device, "KM/H", width - panel, 720 - 28, 14, kDim);
    font_.draw(device, gear, width - 24 - PixelFont::width(gear, 14), 720 - 28, 14, g == 0 ? kAmber : kDim);

    // Top right: recording or replaying.
    if (recording || replaying) {
        const char* tag = replaying ? "REPLAY" : "REC";
        font_.draw(device, tag, width - 24 - PixelFont::width(tag, 14), 24, 14, replaying ? kGreen : kRed);
    }

    // Centre: the countdown, the start, the result.
    if (!race) return;
    // The count shows from 3 s left, as the game's 3, 2, 1 (the hold before
    // it, under the game's track intro, shows nothing).
    const bool countdown = session.phase() == game::RaceSession::Phase::Countdown;
    if ((countdown && session.countLeft() > 0) || (!countdown && time < 1.0f)) {
        const std::string text = countdown ? std::to_string(session.countLeft()) : "GO!";
        const float w = PixelFont::width(text, 84);
        font_.rect(device, (width - w) / 2 - 24, 176, w + 48, 132, kBackdrop);
        font_.draw(device, text, (width - w) / 2, 200, 84, countdown ? kAmber : kGreen);
    } else if (me.finished) {
        const std::string line = "FINISHED " + ordinal(session.position(player));
        const std::string at = clock(me.finishTime);
        const float w = PixelFont::width(line, 42);
        font_.rect(device, (width - w) / 2 - 20, 186, w + 40, 100, kBackdrop);
        font_.draw(device, line, (width - w) / 2, 200, 42, kWhite);
        font_.draw(device, at, (width - PixelFont::width(at, 21)) / 2, 254, 21, kDim);
    }
}

} // namespace play
