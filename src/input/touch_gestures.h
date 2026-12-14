#pragma once

// Taps and swipes from the screen's pointers (platform::PointerEvent): how
// a phone works the game's menus (docs/port/touch.md). Distances are in
// screen heights, so a gesture is the same size on any screen.

#include "platform/platform.h"

#include <cstdint>
#include <map>
#include <set>
#include <vector>

namespace input {

struct Gesture {
    enum class Kind : uint8_t { Tap, Swipe };
    Kind kind = Kind::Tap;
    float x = 0, y = 0;  // where the finger went down (fractions of the window)
    int dx = 0, dy = 0;  // a swipe's direction: one of them -1 or 1 (dy 1: down)
};

class Gestures {
public:
    static constexpr float kTapSlop = 0.04f;      // a tap moves less (screen heights)
    static constexpr float kSwipeLength = 0.08f;  // a swipe moves this far
    static constexpr float kSwipeStep = 0.06f;    // ... then another, each this much further (a drag)
    static constexpr double kTapSeconds = 0.5;    // a tap is let go sooner

    // This frame's events at `now` (seconds) on a screen `aspect` (width
    // over height) wide: the gestures they end or make. A swipe is given
    // as soon as it is long enough, then again each kSwipeStep further
    // along its axis (back the other way: the other direction), so a drag
    // walks a list; that finger then taps no more.
    std::vector<Gesture> update(const std::vector<platform::PointerEvent>& events, double now, float aspect);
    // A finger something else holds (a bar it drags): no tap or swipe from
    // it until it is let go. May come before the update that sees it down.
    void capture(uint64_t id) { captured_.insert(id); }

private:
    struct Track {
        float x0 = 0, y0 = 0;
        double since = 0;
        bool swiped = false;
        bool held = false;        // captured (capture): no gestures at all
        bool across = false;      // the swipe's axis
        float at = 0;             // ... where along it the last swipe was given (screen heights)
    };
    std::map<uint64_t, Track> tracks_;
    std::set<uint64_t> captured_;
};

} // namespace input
