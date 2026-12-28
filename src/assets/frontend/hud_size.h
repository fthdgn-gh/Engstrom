#pragma once

// A race HUD drawn bigger (docs/port/accessibility.md). Each corner of the
// window grows from its own outer edges and the middle about the screen's,
// so what belongs together keeps its shape and the margins stay. Engstrom's
// own; works on any HUD window, the game's or a mod's.

#include "assets/frontend/ui_window.h"

#include <array>
#include <vector>

namespace assets {

struct HudPlace {
    std::array<float, 4> rect{};  // x, y, width, height: fractions of the screen
    float size = 1;               // times its own (its letters' too)
};

// Where each of the window's elements is drawn with the HUD `size` times as
// big, by element index. A side grows only as far as its top and bottom
// groups keep clear of each other. A bar across the screen and what stands
// on it, menus and what waits off the screen keep their places. hud_split's
// halves each grow on their own.
std::vector<HudPlace> hudPlaces(const UiWindow& window, float size);

// A race message's line: a text across the middle (MSG1, CARAHEAD, SPLIT1,
// WRONGWAY1, DRIVERAID1...), with nothing beside it.
bool hudMessage(const UiElement& e);

} // namespace assets
