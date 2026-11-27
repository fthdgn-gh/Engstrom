#pragma once

// engstrom --keys: scripted key presses for testing the game without
// touching the desktop. The presses go through the window's own input
// (platform::Window::scriptKey), so only the game sees them and it needs no
// focus.
//
// The script: steps separated by commas, run in order from the start.
//   enter, esc, up, down, left, right, space, tab, backspace, pgup, pgdn,
//   ins, del, home, end, f1..f12, a..z, 0..9   tap that key (held 0.1 s, then
//                                               0.15 s before the next step)
//   <number>                                    wait that many seconds
//   shot                                        save a screenshot (--shots, or screenshots/)
//   quit                                        close the game
// e.g. --keys "6,enter,1.5,down,down,enter,1,shot,quit"

#include "platform/platform.h"

#include <string>
#include <vector>

namespace engstrom {

class KeyScript {
public:
    // Throws std::invalid_argument naming a step it does not know.
    explicit KeyScript(const std::string& script);

    // Once a frame, before the window polls its events, with the seconds
    // since the game started: presses and releases keys as the script has
    // come to them. Returns what the frame should also do.
    struct Due {
        bool shot = false, quit = false;
    };
    Due update(double now, platform::Window& window);
    bool empty() const { return steps_.empty(); }

private:
    struct Step {
        enum class Kind { Key, Wait, Shot, Quit } kind = Kind::Wait;
        platform::Key key = platform::Key::Count;
        double seconds = 0;
    };
    std::vector<Step> steps_;
    size_t next_ = 0;
    double readyAt_ = 0;  // when the next step may run
    platform::Key held_ = platform::Key::Count;
    double releaseAt_ = 0;
};

} // namespace engstrom
