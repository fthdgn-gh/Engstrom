#include "frontend/colour_chart.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace frontend {

namespace {

// Open: the game turns the channels into whole numbers by truncation or by
// rounding, as a CPU flag says; the port rounds.
int whole(float v) {
    return int(std::nearbyint(std::clamp(v, 0.0f, 255.0f)));
}

uint32_t pack(int r, int g, int b) {
    return 0xff000000u | uint32_t(r) << 16 | uint32_t(g) << 8 | uint32_t(b);
}

} // namespace

uint32_t ColourChart::cell(int column, int row) {
    // The shade: 1 (white) on the top row, 0 the pure hues in the middle,
    // -1 (black) at the bottom.
    const float s = float(11 - row) / 11.0f;
    const int block = column / 7, k = column % 7;
    if (block >= 6) {
        const int g = whole(0.5f * (255.0f * s) + 128.0f);
        return pack(g, g, g);
    }
    const float t = 255.0f / 7.0f * float(k);
    float c[3];
    switch (block) {
        case 0:
            c[0] = 255, c[1] = t, c[2] = 0;
            break;
        case 1:
            c[0] = 255 - t, c[1] = 255, c[2] = 0;
            break;
        case 2:
            c[0] = 0, c[1] = 255, c[2] = t;
            break;
        case 3:
            c[0] = 0, c[1] = 255 - t, c[2] = 255;
            break;
        case 4:
            c[0] = t, c[1] = 0, c[2] = 255;
            break;
        default:
            c[0] = 255, c[1] = 0, c[2] = 255 - t;
            break;
    }
    for (float& v : c) v = s >= 0.0f ? v + 255.0f * s * s : v * (1.0f + s);
    return pack(whole(c[0]), whole(c[1]), whole(c[2]));
}

void ColourChart::find(uint32_t colour) {
    int target[3];
    for (int i = 0; i < 3; ++i) target[i] = whole(float((colour >> (16 - 8 * i)) & 0xff) * (4.0f / 3.0f));
    for (int r = 0; r < kRows; ++r) {
        for (int c = 0; c < kColumns; ++c) {
            const uint32_t v = cell(c, r);
            bool near = true;
            for (int i = 0; i < 3; ++i) near = near && std::abs(int((v >> (16 - 8 * i)) & 0xff) - target[i]) < 8;
            if (near) {
                column_ = c, row_ = r;
                return;
            }
        }
    }
}

void ColourChart::step(const UiKeys& held, float seconds) {
    pulse_ += 2.0f * seconds;
    if (pulse_ > 1.0f) pulse_ = 0.0f;
    wait_ = std::clamp(wait_ - seconds, 0.0f, 0.03f);
    if (wait_ > 0.0f) return;
    // One direction a frame, in the game's order: LEFT, RIGHT, UP, DOWN.
    if (held.left) {
        column_ = std::max(column_ - 1, 0);
    } else if (held.right) {
        column_ = std::min(column_ + 1, kColumns - 1);
    } else if (held.up) {
        row_ = std::max(row_ - 1, 0);
    } else if (held.down) {
        row_ = std::min(row_ + 1, kRows - 1);
    } else {
        return;
    }
    wait_ = 0.03f;
}

uint32_t ColourChart::colour() const {
    const uint32_t v = cell(column_, row_);
    int c[3];
    for (int i = 0; i < 3; ++i) c[i] = whole(float((v >> (16 - 8 * i)) & 0xff) * 0.75f);
    return pack(c[0], c[1], c[2]);
}

void ColourChart::pointAt(float across, float down) {
    column_ = std::clamp(int(across * float(kColumns)), 0, kColumns - 1);
    row_ = std::clamp(int(down * float(kRows)), 0, kRows - 1);
}

} // namespace frontend
