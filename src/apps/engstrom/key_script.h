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
//   event                                       on the career calendar: the
//                                               highlight on the next event to race
//   pinkslip                                    the same, the next pink slip
//   teamrace                                    the same, the next team race
//   start                                       on the grid walk: the focus on
//                                               START RACE
//   challenge:<id>                              on the Challenge Series' race list:
//                                               run it, locked or not (speed-1/3)
//   pad_a, pad_b, pad_x, pad_y, pad_up, pad_down, pad_left, pad_right,
//   pad_start, pad_back, pad_lb, pad_rb, pad_lt, pad_rt
//                                               tap a virtual pad's button
//                                               (letters layout; the D-pad;
//                                               the triggers pulled)
//   pad_unplug, pad_plug                        the virtual pad disconnected,
//                                               connected again
//   tap:<x>:<y>[:<seconds>]                     a finger's tap there (fractions
//                                               of the window: tap:0.5:0.25),
//                                               held that long (0.08 s)
//   drag:<x>:<y>:<x2>:<y2>[:<seconds>]          a finger down at x, y moved to x2, y2
//                                               over that long (0.3 s), then lifted
//   hover:<x>:<y>                               the mouse moved there, no button held
//   wheel:<notches>                             the mouse wheel turned (positive: away)
//   <key or pad word>:<seconds>                 hold it that long (up:20 drives)
//   until:<screen>                              wait until that screen is up (a front
//                                               end window's name, or `race`), then
//                                               0.5 s more for it to settle; after
//                                               120 s a warning and the game closes
//   text:<characters>                           typed, as the PC's typed keys (lower
//                                               case; no commas)
//   if:<screen>:<step>                          the step only while that screen is up
//                                               (if:character:enter); if:message:
//                                               while a message box is up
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
        std::string command;  // a `script` word for the front end (`event`)
        std::string typed;    // characters typed (text:)
    };
    // `screen`: what is up now (the front end's top window, or "race").
    // `message`: a message box is up (if:message:).
    Due update(double now, platform::Window& window, const std::string& screen = {}, bool message = false);
    bool empty() const { return steps_.empty(); }

private:
    struct Step {
        enum class Kind {
            Key,
            Pad,
            PadConnected,
            Tap,
            Hover,
            Wheel,
            Wait,
            Until,
            Shot,
            Quit,
            Command,
            Text
        } kind = Kind::Wait;
        std::string screen;      // Until
        std::string onlyOn;      // if:<screen>: the step only on that screen
        bool connected = false;  // PadConnected
        platform::Key key = platform::Key::Count;
        int padButton = -1, padAxis = -1;  // Pad: a button, or an axis (a trigger) pulled
        double seconds = 0;                // Wait: the wait; Key, Pad: the hold
        float x = 0, y = 0;                // Tap, Hover: where; Wheel: x the notches
        float x2 = 0, y2 = 0;              // Tap: where the finger is moved to (a drag)
        bool drag = false;
    };
    std::vector<Step> steps_;
    size_t next_ = 0;
    double readyAt_ = 0;  // when the next step may run
    platform::Key held_ = platform::Key::Count;
    int heldButton_ = -1, heldAxis_ = -1;  // the virtual pad's, held by a Pad step
    bool fingerDown_ = false;              // a Tap step's finger, lifted at releaseAt_
    float fingerX_ = 0, fingerY_ = 0;
    float dragX0_ = 0, dragY0_ = 0, dragX1_ = 0, dragY1_ = 0;  // a drag's way (fingerDrag_)
    double dragFrom_ = 0;
    bool fingerDrag_ = false;
    double releaseAt_ = 0;
    double untilSince_ = -1;  // when the Until step began
};

} // namespace engstrom
