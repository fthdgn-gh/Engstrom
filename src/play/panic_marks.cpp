#include "play/panic_marks.h"

#include "game/race/race_session.h"
#include "scene/ui/ui_screen.h"

#include <algorithm>
#include <cmath>

namespace play {

namespace {

constexpr float kPanic = 1.9f;     // the meter from which the mark shows
constexpr float kAbove = 120.0f;   // cm over the car's body position (the scene is in cm, as the game)
constexpr float kFade = 10000.0f;  // cm of depth: opaque at the camera, gone at 100 m
constexpr const char* kFont = "goodtime11";
constexpr float kTagAbove = 135.0f;  // the name tags': cm over the car
constexpr float kTagFade = 15000.0f;

// A point over car `i` on the screen and its depth (false: behind the
// camera or past `fade`).
bool project(const game::RaceSession& session, int i, float above, float fade, const PanicView& v, float& sx, float& sy,
             float& z) {
    const core::Mat4 p = session.drawnPlacement(i);
    const float w[3] = {p.m[3], p.m[7] + above, p.m[11]};
    const float* m = v.view.m;
    const float x = m[0] * w[0] + m[1] * w[1] + m[2] * w[2] + m[3];
    const float y = m[4] * w[0] + m[5] * w[1] + m[6] * w[2] + m[7];
    z = m[8] * w[0] + m[9] * w[1] + m[10] * w[2] + m[11];
    if (z <= 0.0f || z >= fade) return false;
    const float tx = std::tan(v.fovX * 0.5f), ty = std::tan(v.fovY * 0.5f);
    const float across = v.across > 0.0f ? v.across : v.width;
    sx = (x / (z * tx) * 0.5f + 0.5f) * across - (across - v.width) * 0.5f;
    sy = (0.5f - y / (z * ty) * 0.5f) * v.height;
    return true;
}

} // namespace

void drawPanicMarks(gfx::Device& device, scene::UiScreen& screen, const game::RaceSession& session,
                    const PanicView& v) {
    if (v.width <= 0.0f || v.height <= 0.0f || v.fovX <= 0.0f || v.fovY <= 0.0f) return;
    const int player = session.playerIndex();
    // Orange-red and yellow by turns, one game step each (the game flips its
    // toggle once a frame at 60 Hz).
    const bool yellow = (session.steps() & 1) != 0;
    const float width = screen.textWidth(v.width, v.height, kFont, "!");
    for (int i = 0; i < session.carCount(); ++i) {
        if (i == player) continue;
        const float meter = session.car(i).ai.meter();
        if (meter < kPanic) continue;
        // 120 cm over the car, in front of the camera and nearer than the
        // fade's end only.
        float sx = 0, sy = 0, z = 0;
        if (!project(session, i, kAbove, kFade, v, sx, sy, z)) continue;
        const float green = yellow ? 236.0f : std::clamp((2.0f - meter) * 236.0f, 0.0f, 236.0f);
        const float colour[4] = {230.0f / 255.0f, std::round(green) / 255.0f, 0.0f, 1.0f - z / kFade};
        // Centred across the point, the point the text's baseline.
        screen.drawText(device, v.width, v.height, kFont, std::trunc(sx - width * 0.5f), std::trunc(sy), "!", colour);
    }
}

void drawNameTags(gfx::Device& device, scene::UiScreen& screen, const game::RaceSession& session, const PanicView& v,
                  const std::vector<NameTag>& tags) {
    // docs/formats/opponents.md, "Name tags".
    if (v.width <= 0.0f || v.height <= 0.0f || v.fovX <= 0.0f || v.fovY <= 0.0f) return;
    const bool flash = (session.steps() & 1) != 0;
    for (int i = 0; i < session.carCount() && size_t(i) < tags.size(); ++i) {
        const NameTag& tag = tags[size_t(i)];
        if (tag.crew.empty() && tag.driver.empty()) continue;
        float sx = 0, sy = 0, z = 0;
        if (!project(session, i, kTagAbove, kTagFade, v, sx, sy, z)) continue;
        const float meter = session.car(i).ai.meter();
        const float green = flash && meter > kPanic ? 236.0f : std::clamp((2.0f - meter) * 236.0f, 0.0f, 236.0f);
        const float colour[4] = {tag.white ? 1.0f : 230.0f / 255.0f, tag.white ? 1.0f : std::round(green) / 255.0f,
                                 tag.white ? 1.0f : 0.0f, 1.0f - z / kTagFade};
        // Each line centred across the point; each line's place from the
        // last one's, truncated (the game's text call truncates in place).
        // The game's steps, in proportion to the text (UiScreen::textStep:
        // they overlapped with the game's larger font files).
        float y = std::trunc(sy);
        const float unit = screen.textStep(v.width, v.height, kFont, 1.0f);
        const auto line = [&](const std::string& text, float dy) {
            y = std::trunc(y + dy * unit);
            if (text.empty()) return;
            const float w = screen.textWidth(v.width, v.height, kFont, text);
            screen.drawText(device, v.width, v.height, kFont, std::trunc(sx - w * 0.5f), y, text, colour);
        };
        line(tag.crew, 0.0f);
        line(tag.driver, 15.0f);
        if (!tag.bet.empty()) line(tag.bet, -30.0f);
        if (!tag.sideBet.empty()) line(tag.sideBet, -30.0f);
    }
}

void drawOnlineLabels(gfx::Device& device, scene::UiScreen& screen, const game::RaceSession& session,
                      const PanicView& v, const std::vector<std::string>& labels, int followed) {
    if (v.width <= 0.0f || v.height <= 0.0f || v.fovX <= 0.0f || v.fovY <= 0.0f) return;
    for (int i = 0; i < session.carCount() && size_t(i) < labels.size(); ++i) {
        const std::string& text = labels[size_t(i)];
        if (text.empty()) continue;
        const float w = screen.textWidth(v.width, v.height, kFont, text);
        if (i == followed) {
            const float colour[4] = {1.0f, 1.0f, 0.0f, 1.0f};
            screen.drawText(device, v.width, v.height, kFont, std::trunc(v.width * 0.5f - w * 0.5f),
                            std::trunc(v.height * 0.84f), text, colour);
            continue;
        }
        float sx = 0, sy = 0, z = 0;
        if (!project(session, i, kAbove, kFade, v, sx, sy, z)) continue;
        const float colour[4] = {1.0f, 1.0f, 0.0f, 1.0f - z / kFade};
        screen.drawText(device, v.width, v.height, kFont, std::trunc(sx - w * 0.5f), std::trunc(sy), text, colour);
    }
}

void drawWaitingLine(gfx::Device& device, scene::UiScreen& screen, const PanicView& v, const std::string& text) {
    if (v.width <= 0.0f || v.height <= 0.0f || text.empty()) return;
    const float colour[4] = {1.0f, 1.0f, 0.0f, 1.0f};
    const float w = screen.textWidth(v.width, v.height, kFont, text);
    screen.drawText(device, v.width, v.height, kFont, std::trunc(v.width * 0.5f - w * 0.5f), std::trunc(v.height * 0.5f),
                    text, colour);
}

} // namespace play
