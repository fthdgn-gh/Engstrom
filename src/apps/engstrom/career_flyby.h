#pragma once

// The career's opening (`DemoFlyby`; docs/formats/career.md, "The
// opening"): before T.K.'s challenge, the city map turning slowly above a
// district while the narrator speaks, faded in from black and out again.
// SELECT skips it.

#include "core/math.h"
#include "frontend/ui_input.h"
#include "gfx/device.h"
#include "play/front_end_window.h"
#include "play/route_preview.h"

#include <memory>
#include <string>

namespace engstrom {

class CareerFlyby {
public:
    CareerFlyby(gfx::Device& device, std::string gameDir, bool widescreen)
        : device_(device), gameDir_(std::move(gameDir)), widescreen_(widescreen) {}
    void setWidescreen(bool on);

    // As the window opens: its map turning about `pivot` (the orbit goes on
    // from where the last opening left it), the screen black.
    void open(play::FrontEndWindow& w, core::Vec3 pivot);

    // One front-end update. `narrating`: the narration still plays.
    enum class Step {
        None,
        Narrate,  // start the narration now
        Done,     // over: leave
        Skipped,  // SELECT: leave at once
    };
    Step step(play::FrontEndWindow& w, frontend::UiCode code, float seconds, bool narrating);

    // The map, each frame drawn.
    void animate(float seconds);

private:
    gfx::Device& device_;
    std::string gameDir_;
    bool widescreen_;
    std::unique_ptr<play::RoutePreview> map_;  // kept: the next opening turns on from here
    float fade_ = 0;                           // the fade's time left, 1 -> 0
    bool narrated_ = false;                    // the narration started (the fades after it go to black)
    bool fadingOut_ = false;
    bool done_ = false;
};

} // namespace engstrom
