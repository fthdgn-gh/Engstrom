#pragma once

// The front end's black fade: a black quad over the whole screen, over
// every window (the game's window manager draws it last).

#include "gfx/device.h"

namespace play {

class ScreenFade {
public:
    explicit ScreenFade(gfx::Device& device);
    ~ScreenFade();
    ScreenFade(const ScreenFade&) = delete;
    ScreenFade& operator=(const ScreenFade&) = delete;

    // Inside a frame, after everything else: black at `alpha` (0..1; 0
    // draws nothing).
    void draw(float alpha) const;

private:
    gfx::Device& device_;
    gfx::MeshId quad_ = 0;
};

} // namespace play
