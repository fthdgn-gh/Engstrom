#pragma once

// The flashing "!" over an opponent under pressure: every car but the
// player's whose driver's meter is at 1.9 or more (it makes mistakes then).
// docs/formats/opponents.md, "Panic".

#include "core/math.h"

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
    float width = 0;  // the screen, pixels
    float height = 0;
};

// Draws the marks over the scene with `screen`'s fonts (the race HUD's).
void drawPanicMarks(gfx::Device& device, scene::UiScreen& screen, const game::RaceSession& session,
                    const PanicView& view);

} // namespace play
