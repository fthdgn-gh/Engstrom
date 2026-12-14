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
};

// The target at x, y. `reach`: how big a finger is (pixels): arrows,
// buttons and prompts smaller than that answer within it. An option's
// value line (‹ value ›) answers anywhere between its arrows: the left half
// steps back, the right half on. A menu's rows answer across the width of
// its widest row. `promptAction`: a picture's UI action, "" none.
PointerTarget pointerTarget(const std::vector<PointerItem>& items, float x, float y, float reach,
                            const std::function<std::string(const std::string&)>& promptAction);

} // namespace frontend
