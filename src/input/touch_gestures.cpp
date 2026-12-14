#include "input/touch_gestures.h"

#include <cmath>

namespace input {

std::vector<Gesture> Gestures::update(const std::vector<platform::PointerEvent>& events, double now, float aspect) {
    using Kind = platform::PointerEvent::Kind;
    std::vector<Gesture> out;
    for (const platform::PointerEvent& e : events) {
        if (e.kind == Kind::Down) {
            tracks_[e.at.id] = {e.at.x, e.at.y, now, captured_.count(e.at.id) > 0};
            continue;
        }
        if (captured_.count(e.at.id)) {
            if (const auto it = tracks_.find(e.at.id); it != tracks_.end()) it->second.swiped = true;
        }
        if (e.kind == Kind::Up) captured_.erase(e.at.id);
        const auto it = tracks_.find(e.at.id);
        if (it == tracks_.end()) continue;
        Track& t = it->second;
        // Moved, in screen heights.
        const float mx = (e.at.x - t.x0) * aspect, my = e.at.y - t.y0;
        const float moved = std::hypot(mx, my);
        if (!t.swiped && moved >= kSwipeLength) {
            Gesture g{Gesture::Kind::Swipe, t.x0, t.y0};
            if (std::fabs(mx) > std::fabs(my)) {
                g.dx = mx > 0 ? 1 : -1;
            } else {
                g.dy = my > 0 ? 1 : -1;
            }
            out.push_back(g);
            t.swiped = true;
        }
        if (e.kind == Kind::Up) {
            if (!t.swiped && !e.canceled && moved < kTapSlop &&
                (now - t.since <= kTapSeconds || e.at.id == platform::Pointer::kMouse)) {  // (a click as slow as it likes)
                out.push_back({Gesture::Kind::Tap, t.x0, t.y0});
            }
            tracks_.erase(it);
        }
    }
    return out;
}

} // namespace input
