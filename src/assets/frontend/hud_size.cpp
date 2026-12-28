#include "assets/frontend/hud_size.h"

#include "core/text.h"

#include <algorithm>
#include <cmath>

namespace assets {

namespace {

constexpr float kAcross = 0.9f;  // an element this wide spans the screen
constexpr float kSide = 0.2f;    // a side's groups start this near the screen's edge

struct Group {
    bool any = false;
    float left = 1, right = 0, top = 1, bottom = 0;

    float height() const { return any ? bottom - top : 0.0f; }
    void add(const UiElement& e) {
        any = true;
        left = std::min(left, e.x);
        right = std::max(right, e.x + e.width);
        top = std::min(top, e.y);
        bottom = std::max(bottom, e.y + e.height);
    }
};

// -1 the left's, 1 the right's, 0 the middle's. By the element's edges: a
// left-hand caption's box may reach past the middle.
int sideOf(const UiElement& e) {
    const bool left = e.x < kSide, right = e.x + e.width > 1.0f - kSide;
    return left == right ? 0 : left ? -1 : 1;
}

} // namespace

bool hudMessage(const UiElement& e) {
    return core::toLower(e.type) == "text" && e.width >= 0.3f && std::fabs(e.x + e.width / 2 - 0.5f) < 0.03f;
}

std::vector<HudPlace> hudPlaces(const UiWindow& window, float size) {
    const bool split = window.find("SPEED2") != nullptr;
    const float half = split ? 0.5f : 1.0f;
    const auto centreY = [](const UiElement& e) { return e.y + e.height / 2; };

    std::vector<const UiElement*> bars;
    for (const UiElement& e : window.elements) {
        if (core::toLower(e.type) == "box" && e.width >= kAcross && e.y < 1.0f) bars.push_back(&e);
    }
    const auto stays = [&](const UiElement& e) {
        if (core::toLower(e.type) == "menu" || e.y < 0.0f || e.y >= 1.0f || e.x >= 1.0f) return true;
        const float y = centreY(e);
        return std::any_of(bars.begin(), bars.end(),
                           [&](const UiElement* bar) { return y >= bar->y && y <= bar->y + bar->height; });
    };

    // [the split screen's half][left, middle, right][top, bottom]
    Group groups[2][3][2];
    const auto halfOf = [&](const UiElement& e) { return split && centreY(e) >= 0.5f ? 1 : 0; };
    const auto lower = [&](const UiElement& e) { return centreY(e) - float(halfOf(e)) * half >= half / 2 ? 1 : 0; };
    for (const UiElement& e : window.elements) {
        if (!stays(e)) groups[halfOf(e)][sideOf(e) + 1][lower(e)].add(e);
    }

    std::vector<HudPlace> places;
    places.reserve(window.elements.size());
    for (const UiElement& e : window.elements) {
        HudPlace p{{e.x, e.y, e.width, e.height}, 1.0f};
        if (!stays(e)) {
            const int side = sideOf(e);
            const Group(&column)[2] = groups[halfOf(e)][side + 1];
            const Group& own = column[lower(e)];
            const float from = column[0].any ? column[0].top : float(halfOf(e)) * half;
            const float to = column[1].any ? column[1].bottom : float(halfOf(e) + 1) * half;
            const float used = column[0].height() + column[1].height();
            const float fits = used > 0.0f ? (to - from) / used : size;
            p.size = std::clamp(size, 1.0f, std::max(1.0f, fits));
            const float x = side < 0 ? own.left : side > 0 ? own.right : 0.5f;
            const float y = lower(e) ? own.bottom : own.top;
            p.rect = {x + (e.x - x) * p.size, y + (e.y - y) * p.size, e.width * p.size, e.height * p.size};
        }
        places.push_back(p);
    }
    return places;
}

} // namespace assets
