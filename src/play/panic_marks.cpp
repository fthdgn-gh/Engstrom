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

} // namespace

void drawPanicMarks(gfx::Device& device, scene::UiScreen& screen, const game::RaceSession& session,
                    const PanicView& v) {
    if (v.width <= 0.0f || v.height <= 0.0f || v.fovX <= 0.0f || v.fovY <= 0.0f) return;
    const int player = session.playerIndex();
    // Orange-red and yellow by turns, one game step each (the game flips its
    // toggle once a frame at 60 Hz).
    const bool yellow = (session.steps() & 1) != 0;
    const float tx = std::tan(v.fovX * 0.5f), ty = std::tan(v.fovY * 0.5f);
    const float width = screen.textWidth(v.width, v.height, kFont, "!");
    for (int i = 0; i < session.carCount(); ++i) {
        if (i == player) continue;
        const float meter = session.car(i).ai.meter();
        if (meter < kPanic) continue;
        // 120 cm over the car, into the camera's space.
        const core::Mat4 p = session.drawnPlacement(i);
        const float w[3] = {p.m[3], p.m[7] + kAbove, p.m[11]};
        const float* m = v.view.m;
        const float x = m[0] * w[0] + m[1] * w[1] + m[2] * w[2] + m[3];
        const float y = m[4] * w[0] + m[5] * w[1] + m[6] * w[2] + m[7];
        const float z = m[8] * w[0] + m[9] * w[1] + m[10] * w[2] + m[11];
        // In front of the camera and nearer than the fade's end only.
        if (z <= 0.0f || z >= kFade) continue;
        const float sx = (x / (z * tx) * 0.5f + 0.5f) * v.width;
        const float sy = (0.5f - y / (z * ty) * 0.5f) * v.height;
        const float green = yellow ? 236.0f : std::clamp((2.0f - meter) * 236.0f, 0.0f, 236.0f);
        const float colour[4] = {230.0f / 255.0f, std::round(green) / 255.0f, 0.0f, 1.0f - z / kFade};
        // Centred across the point, the point the text's baseline.
        screen.drawText(device, v.width, v.height, kFont, std::trunc(sx - width * 0.5f), std::trunc(sy), "!", colour);
    }
}

} // namespace play
