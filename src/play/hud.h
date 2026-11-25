#pragma once

// The viewer's debug race HUD (--debug-hud): lap (of the total), race time, last and best lap,
// position, speed and gear for the player's car; the countdown and the
// result; a REC or REPLAY tag. Not the game's HUD (its ui.dat screens and
// fonts are not decoded yet): a plain readout to drive and record by.

#include "game/race/race_session.h"
#include "play/pixel_font.h"

namespace play {

class Hud {
public:
    explicit Hud(gfx::Device& device) : font_(device) {}

    // Between beginFrame and endFrame, after the scene.
    void draw(gfx::Device& device, const game::RaceSession& session, bool recording, bool replaying);

private:
    PixelFont font_;
};

} // namespace play
