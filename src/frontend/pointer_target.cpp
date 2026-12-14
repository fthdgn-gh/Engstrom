#include "frontend/pointer_target.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

namespace frontend {

namespace {

// A value's control: an option's arrow pair (or a lone arrow), a slider's
// minus or plus.
struct Zone {
    float x0, x1, y0, y1;  // where it answers
    float tx0, tx1;        // its pictures' own span (y: cy +- h/2), not padded
    float cy, h;           // its line's middle and its pictures' height
    float mid;             // a pair's middle (left of it steps back); unused otherwise
    int arrow;             // a lone control's direction; 0: a pair
    bool slider;
};

bool isArrow(const PointerItem& d) {
    return d.texture == "ui_arrows" || d.texture == "ui_opts_minus" || d.texture == "ui_opts_plus";
}

std::vector<Zone> zones(const std::vector<PointerItem>& items, float reach) {
    std::vector<Zone> out;
    std::vector<bool> paired(items.size(), false);
    const auto pad = [&](float size) { return std::max(0.0f, reach - size) * 0.5f; };
    for (size_t i = 0; i < items.size(); ++i) {
        const PointerItem& d = items[i];
        if (!d.visible || !isArrow(d) || paired[i]) continue;
        const float cy = d.y + d.h * 0.5f, halfTall = std::max(d.h, reach) * 0.5f;
        if (d.texture == "ui_arrows") {
            // Its pair: the nearest arrow to its right on its line.
            size_t partner = items.size();
            for (size_t j = 0; j < items.size(); ++j) {
                const PointerItem& o = items[j];
                if (j == i || !o.visible || o.texture != "ui_arrows" || o.x <= d.x) continue;
                if (std::fabs(o.y + o.h * 0.5f - cy) >= d.h) continue;
                if (partner == items.size() || o.x < items[partner].x) partner = j;
            }
            if (partner < items.size()) {
                const PointerItem& o = items[partner];
                paired[partner] = true;
                out.push_back({d.x - pad(d.w), o.x + o.w + pad(o.w), cy - halfTall, cy + halfTall, d.x, o.x + o.w, cy,
                               d.h, (d.x + o.x + o.w) * 0.5f, 0, false});
                continue;
            }
        }
        // (A right arrow seen before its left one is taken as its pair's.)
        bool isPartner = false;
        for (size_t j = 0; j < items.size() && d.texture == "ui_arrows"; ++j) {
            const PointerItem& o = items[j];
            if (j != i && o.visible && o.texture == "ui_arrows" && o.x < d.x &&
                std::fabs(o.y + o.h * 0.5f - cy) < o.h)
                isPartner = true;
        }
        if (isPartner) continue;
        out.push_back({d.x - pad(d.w), d.x + d.w + pad(d.w), cy - halfTall, cy + halfTall, d.x, d.x + d.w, cy, d.h,
                       0.0f, d.texture == "ui_opts_minus" ? -1 : 1, d.texture != "ui_arrows"});
    }
    return out;
}

// The row or button a value's control belongs to: a row at its height, else
// a button at its height, else the nearest button just above (an options
// page puts the value's line under its button's name).
void owner(const std::vector<PointerItem>& items, const Zone& z, PointerTarget& out) {
    for (const PointerItem& r : items) {
        if (r.row < 0 || r.across || r.menu.empty() || !r.visible || z.cy < r.y || z.cy >= r.y + r.h) continue;
        out.menu = r.menu, out.row = r.row;
        return;
    }
    for (const PointerItem& b : items) {
        if (b.button && b.visible && z.cy >= b.y && z.cy < b.y + b.h) {
            out.button = b.element;
            return;
        }
    }
    float nearest = z.h * 3.0f;
    for (const PointerItem& b : items) {
        if (!b.button || !b.visible) continue;
        const float gap = z.cy - (b.y + b.h);
        if (gap >= 0.0f && gap < nearest) {
            nearest = gap;
            out.button = b.element;
        }
    }
}

} // namespace

PointerTarget pointerTarget(const std::vector<PointerItem>& items, float x, float y, float reach,
                            const std::function<std::string(const std::string&)>& promptAction) {
    PointerTarget out;
    const std::vector<Zone> all = zones(items, reach);
    // A value's control first (a wide row may lie under it): the one whose
    // line is nearest.
    const Zone* best = nullptr;
    for (const Zone& z : all) {
        if (x < z.x0 || x >= z.x1 || y < z.y0 || y >= z.y1) continue;
        if (!best || std::fabs(y - z.cy) < std::fabs(y - best->cy)) best = &z;
    }
    // A row or button touched on its own box (no padding).
    const auto onOwnBox = [&] {
        for (const PointerItem& d : items) {
            if (!d.visible || isArrow(d) || !(d.button || (d.row >= 0 && !d.menu.empty()))) continue;
            if (x >= d.x && x < d.x + d.w && y >= d.y && y < d.y + d.h) return true;
        }
        return false;
    };
    // A bar, on its box a finger high: where along it (a meter's value runs
    // across its whole box, a slider's knob stops 8 % short of each end).
    for (const PointerItem& d : items) {
        if (d.bar.empty() || !d.visible || d.w <= 0.0f) continue;
        const float cy = d.y + d.h * 0.5f, half = std::max(d.h, reach) * 0.5f;
        if (x < d.x || x >= d.x + d.w || std::fabs(y - cy) >= half) continue;
        if ((y < d.y || y >= d.y + d.h) && onOwnBox()) continue;  // (only its padding)
        const bool chart = d.bar == "colourchart";
        if (chart && (y < d.y || y >= d.y + d.h)) continue;  // (a grid: its own box only)
        const float end = d.bar == "slider" ? 0.08f * d.w : 0.0f;
        out.bar = d.element, out.barFrom = d.x + end, out.barTo = d.x + d.w - end;
        if (chart) {
            out.barTop = d.y, out.barBottom = d.y + d.h;
            return out;
        }
        owner(items, Zone{d.x, d.x + d.w, d.y, d.y + d.h, d.x, d.x + d.w, cy, d.h, 0.0f, 0, false}, out);
        if (!out.button.empty()) out.valueRow = true;
        return out;
    }
    // Only its padding: a row or button touched on its own box wins (DONE
    // just under a slider's minus).
    if (best && !(x >= best->tx0 && x < best->tx1 && std::fabs(y - best->cy) < best->h * 0.5f) && onOwnBox()) {
        best = nullptr;
    }
    if (best) {
        out.arrow = best->arrow != 0 ? best->arrow : (x < best->mid ? -1 : 1);
        out.slider = best->slider;
        owner(items, *best, out);
        if (!out.button.empty()) out.valueRow = true;
        return out;
    }
    // Buttons padded to a finger's height overlap where they sit close (the
    // controls page): the one touched on its own box, else the nearest.
    const PointerItem* nearestButton = nullptr;
    float nearestGap = 0.0f;
    for (const PointerItem& d : items) {
        if (!d.button || !d.visible) continue;
        const float pad = std::max(0.0f, reach - d.h) * 0.5f;
        if (x < d.x || x >= d.x + d.w || y < d.y - pad || y >= d.y + d.h + pad) continue;
        const float gap = y < d.y ? d.y - y : y >= d.y + d.h ? y - (d.y + d.h) : 0.0f;
        if (!nearestButton || gap < nearestGap) nearestButton = &d, nearestGap = gap;
    }
    // A menu's rows answer across its widest row.
    std::map<std::string, std::pair<float, float>> span;
    for (const PointerItem& r : items) {
        if (r.row < 0 || r.across || r.menu.empty() || !r.visible) continue;
        auto [it, added] = span.try_emplace(r.menu, r.x, r.x + r.w);
        if (!added) it->second = {std::min(it->second.first, r.x), std::max(it->second.second, r.x + r.w)};
    }
    for (auto it = items.rbegin(); it != items.rend(); ++it) {
        const PointerItem& d = *it;
        if (!d.visible) continue;
        if (d.row >= 0) {
            if (d.menu.empty()) continue;  // (a menu no one steps: the race's)
            float x0 = d.x, x1 = d.x + d.w, y0 = d.y, y1 = d.y + d.h;
            if (!d.across) {
                const auto s = span.find(d.menu);
                x0 = s->second.first, x1 = s->second.second;
                // ... and down to halfway to the rows next to it (half a
                // finger at most), so a finger between two rows finds one.
                float above = reach * 0.5f, below = reach * 0.5f;
                for (const PointerItem& o : items) {
                    if (&o == &d || o.menu != d.menu || o.row < 0 || o.across || !o.visible) continue;
                    if (o.y < d.y) above = std::min(above, std::max(0.0f, d.y - (o.y + o.h)) * 0.5f);
                    if (o.y > d.y) below = std::min(below, std::max(0.0f, o.y - (d.y + d.h)) * 0.5f);
                }
                y0 -= above, y1 += below;
            }
            if (x < x0 || x >= x1 || y < y0 || y >= y1) continue;
            out.menu = d.menu, out.row = d.row, out.across = d.across;
            return out;
        }
        // A button: its box, a finger's height at least.
        if (d.button) {
            if (&d != nearestButton) continue;
            out.button = d.element;
            for (const Zone& z : all) {
                PointerTarget o;
                owner(items, z, o);
                if (o.button == d.element) out.valueRow = true;
            }
            return out;
        }
        // A prompt: its picture, a finger's height at least, and the
        // caption beside it (to its right, about four times its height).
        // The game's small up/down pair (the car select's COLOR): UP on its
        // top half, DOWN on its bottom one, UP on its caption.
        const bool upDown = d.texture == "ui_arrow_mini";
        const std::string action = upDown ? std::string("UP") : d.texture.empty() ? std::string() : promptAction(d.texture);
        if (action.empty()) continue;
        const float tall = std::max(d.h, reach), cy = d.y + d.h * 0.5f;
        if (x < d.x - tall * 0.25f || x >= d.x + d.w + tall * 4.0f || y < cy - tall * 0.5f || y >= cy + tall * 0.5f) {
            continue;
        }
        out.action = upDown && x < d.x + d.w && y >= d.y + d.h * 0.5f ? std::string("DOWN") : action;
        return out;
    }
    return out;
}

} // namespace frontend
