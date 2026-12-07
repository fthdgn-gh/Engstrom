#pragma once

// A menu's behaviour: the selection and how it moves, the eased highlight,
// the rows sliding in when the window opens, the pulse, and the sounds that
// go with them (docs/formats/front-end.md, "Menus"). Pure state, stepped by
// the window that shows it; the drawing reads position(), rowShift() and
// pulse().

#include "frontend/ui_input.h"

#include <string>
#include <vector>

namespace frontend {

struct MenuItem {
    std::string caption;  // the caption line as written ("-1" or empty: none)
    float value = 0;      // a number the window's logic finds the item by
    std::string action;   // the word the window's logic acts on
    int help = -1;        // the help text's caption line, -1 none
    bool enabled = true;
};

class Menu {
public:
    explicit Menu(bool vertical = true) : vertical_(vertical) {}

    void setItems(std::vector<MenuItem> items);
    const std::vector<MenuItem>& items() const { return items_; }
    void setEnabled(int index, bool enabled);
    bool vertical() const { return vertical_; }

    // Selects `index` at once (no easing), clamped to the items.
    void select(int index);
    // Moves the selection to `index` as a step's move does (the highlight
    // eases there): a touch on that row. False when it is not an enabled
    // row other than the selected one.
    bool moveTo(int index);
    int selected() const { return selected_; }
    const MenuItem* selectedItem() const;       // null when empty
    int find(const std::string& action) const;  // the first item with that action word (any case), -1 none

    // The window opened: the rows slide in again from the first.
    void restartSlideIn();
    // How many rows below its top row a vertical list keeps in view (the
    // drawing knows: max(1, trunc(box height / row pitch - 1))); 0: no
    // scrolling.
    void setVisibleRows(int rows) { visibleRows_ = rows; }
    // A vertical list swooshes only for rows that come in on screen: row k
    // (from 1) when k < `limit` (the window works it out from the menu's
    // top, its row pitch and the screen's height). Unset: every row.
    void setSwooshLimit(float limit) { swooshLimit_ = limit; }
    int topRow() const { return top_; }
    // The list is scrolling: its rows move with the eased position.
    bool scrolling() const { return scrolling_; }

    // What a step did, for the window to act on.
    struct Step {
        bool moved = false;  // the selection changed: play SELECT, refresh the help text
        int swooshes = 0;    // captioned rows that came in: one SWOOSH each
    };
    // One step of `seconds` with this step's input code (directions move
    // the selection; select and back are the window's).
    Step step(UiCode code, float seconds);
    // Straight to the end of the slide-in (input during the transitions).
    void finishSlideIn();

    float position() const { return position_; }  // the eased highlight row
    // Selects `index` and puts the position on it: a list of bars that
    // follows its text list (the window sets it after every step).
    void follow(int index) { select(index); }
    // How far row `i` still is from its place, in widths of the widest
    // item (0 in place; 1 or more not in yet).
    float rowShift(int i) const;
    bool slidingIn() const { return revealed_ < float(items_.size()); }
    float revealed() const { return revealed_; }  // rows slid in so far (up to the item count)
    // The selected caption's alpha: it dims to a quarter and back about
    // every two thirds of a second (always 1 without its animation).
    float captionAlpha() const;
    // The selected row drawn like the others: no dim, no ghosts (a window
    // that drops the menu's highlight animation, the CARS IN GROUP list).
    void dropHighlight() { highlightAnimated_ = false; }
    bool highlightAnimated() const { return highlightAnimated_; }

private:
    bool vertical_;
    std::vector<MenuItem> items_;
    int selected_ = 0;
    float position_ = 0;
    float revealed_ = 0;
    int swooshed_ = 1;  // the next row number (from 1) to swoosh at
    bool highlightAnimated_ = true;
    float dip_ = 1;  // the caption's dim, 1 down to -1 at 3 a second
    int visibleRows_ = 0, top_ = 0;
    float swooshLimit_ = 1e30f;
    bool scrolling_ = false;
    void scrollTo(int selected);
};

} // namespace frontend
