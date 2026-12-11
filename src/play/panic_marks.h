#pragma once

// The flashing "!" over an opponent under pressure: every car but the
// player's whose driver's meter is at 1.9 or more (it makes mistakes then).
// docs/formats/opponents.md, "Panic"; and in its place for 2 s after a crew
// order or a watched race's car switch, the name tags ("Name tags").

#include "core/math.h"

#include <string>
#include <vector>

namespace gfx {
class Device;
}
namespace game {
class RaceSession;
}
namespace scene {
class UiScreen;
}

namespace play {

struct PanicView {
    core::Mat4 view;  // world to camera (left-handed, z ahead)
    float fovX = 0;   // radians
    float fovY = 0;   // radians
    float width = 0;  // the layout area (ScreenSettings::layoutWidth), pixels
    float height = 0;
    float across = 0;  // the whole screen's width, the view's (0: `width`)
};

// Draws the marks over the scene with `screen`'s fonts (the race HUD's).
void drawPanicMarks(gfx::Device& device, scene::UiScreen& screen, const game::RaceSession& session,
                    const PanicView& view);

// A car's name tag: up to four lines (empty: not drawn), white for the
// player's crew.
struct NameTag {
    std::string crew, driver, bet, sideBet;
    bool white = false;
};
// Draws `tags` (by car; the player's own car has none) over the scene.
void drawNameTags(gfx::Device& device, scene::UiScreen& screen, const game::RaceSession& session, const PanicView& view,
                  const std::vector<NameTag>& tags);
// A LAN race's car labels (docs/formats/front-end.md, "LAN"): `labels` by
// car (empty: none), opaque yellow in goodtime11, 120 cm over the car and
// fading out by 100 m of depth; car `followed` (a watcher's, -1 none) at the
// view's bottom centre instead (x half across, y 0.84 down).
void drawOnlineLabels(gfx::Device& device, scene::UiScreen& screen, const game::RaceSession& session,
                      const PanicView& view, const std::vector<std::string>& labels, int followed);
// "Waiting for players..." (`text`), centred on the view, as the labels.
void drawWaitingLine(gfx::Device& device, scene::UiScreen& screen, const PanicView& view, const std::string& text);

} // namespace play
