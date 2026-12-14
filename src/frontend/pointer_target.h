#pragma once

// What a pointer (a finger, the mouse) is on in a menu window: worked out
// from where the window last drew its rows, buttons and pictures
// (docs/port/touch.md, "Menus"). Pure: the window hands in what it drew.

#include <functional>
#include <string>
#include <vector>

namespace frontend {

// One thing the window drew, in drawing order (the last on top).
struct PointerItem {
    float x = 0, y = 0, w = 0, h = 0;  // its box (pixels)
    std::string element;               // its element's id
    int row = -1;                      // a menu's row; -1: the element itself
    bool across = false;               // a horizontal menu's row
    std::string menu;                  // a row's menu (the list it counts as), "" none
    std::string texture;               // lower case; "" none
    bool button = false;               // a Button element
    std::string bar;                   // "meter", "slider": a horizontal bar; "colourchart": a grid; "" none
    bool visible = true;
};

struct PointerTarget {
    std::string menu;     // a row's menu; "" none
    int row = -1;         // ... its row
    bool across = false;  // ... a horizontal menu's
    std::string button;   // a Button element ("" none)
    bool valueRow = false;  // ... one whose value is stepped by arrows or a slider
    std::string action;   // a key prompt's UI action (SELECT, BACK...); "" none
    int arrow = 0;        // a value stepped: -1 back, 1 on (its row or button above)
    bool slider = false;  // ... a slider's - or + (it moves while held)
    std::string bar;      // a bar touched (its element; its row or button above as for arrows)
    float barFrom = 0, barTo = 0;  // ... its value's track: 0 at barFrom, 1 at barTo (pixels)
    float barTop = 0, barBottom = 0;  // ... a chart's: its rows from barTop to barBottom (0 for a bar)
};

// A bar's value at x: where along its track (0..1).
inline float barValue(const PointerTarget& t, float x) {
    const float v = t.barTo > t.barFrom ? (x - t.barFrom) / (t.barTo - t.barFrom) : 0.0f;
    return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
}

// The target at x, y. `reach`: how big a finger is (pixels): arrows,
// buttons and prompts smaller than that answer within it. An option's
// value line (‹ value ›) answers anywhere between its arrows: the left half
// steps back, the right half on. A menu's rows answer across the width of
// its widest row. A bar (a meter, a slider) answers on its box, a finger
// high at least, and gives where along it. `promptAction`: a picture's UI
// action, "" none.
PointerTarget pointerTarget(const std::vector<PointerItem>& items, float x, float y, float reach,
                            const std::function<std::string(const std::string&)>& promptAction);

} // namespace frontend
