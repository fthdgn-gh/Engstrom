#include "input/touch_gestures.h"

#include <cmath>

namespace input {

std::vector<Gesture> Gestures::update(const std::vector<platform::PointerEvent>& events, double now, float aspect) {
    using Kind = platform::PointerEvent::Kind;
    std::vector<Gesture> out;
    for (const platform::PointerEvent& e : events) {
        if (e.kind == Kind::Down) {
            Track t{e.at.x, e.at.y, now};
            t.held = captured_.count(e.at.id) > 0;
            tracks_[e.at.id] = t;
            continue;
        }
        if (captured_.count(e.at.id)) {
            if (const auto it = tracks_.find(e.at.id); it != tracks_.end()) it->second.held = true;
        }
        if (e.kind == Kind::Up) captured_.erase(e.at.id);
        const auto it = tracks_.find(e.at.id);
        if (it == tracks_.end()) continue;
        Track& t = it->second;
        // Moved, in screen heights.
        const float mx = (e.at.x - t.x0) * aspect, my = e.at.y - t.y0;
        const float moved = std::hypot(mx, my);
        if (!t.held && !t.swiped && moved >= kSwipeLength) {
            Gesture g{Gesture::Kind::Swipe, t.x0, t.y0};
            t.across = std::fabs(mx) > std::fabs(my);
            t.at = t.across ? mx : my;
            (t.across ? g.dx : g.dy) = t.at > 0 ? 1 : -1;
            out.push_back(g);
            t.swiped = true;
        } else if (!t.held && t.swiped) {
            // On along the swipe's axis (or back): another step each kSwipeStep.
            const float along = t.across ? mx : my;
            while (std::fabs(along - t.at) >= kSwipeStep) {
                Gesture g{Gesture::Kind::Swipe, t.x0, t.y0};
                const int sign = along > t.at ? 1 : -1;
                (t.across ? g.dx : g.dy) = sign;
                t.at += float(sign) * kSwipeStep;
                out.push_back(g);
            }
        }
        if (e.kind == Kind::Up) {
            if (!t.swiped && !t.held && !e.canceled && moved < kTapSlop &&
                (now - t.since <= kTapSeconds || e.at.id == platform::Pointer::kMouse)) {  // (a click as slow as it likes)
                out.push_back({Gesture::Kind::Tap, t.x0, t.y0});
            }
            tracks_.erase(it);
        }
    }
    return out;
}

} // namespace input
