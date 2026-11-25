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
    std::string caption;
    float value = 0;     // a number the window's logic finds the item by
    std::string action;  // the word the window's logic acts on
    int help = -1;       // the help text's caption line, -1 none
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
    int selected() const { return selected_; }
    const MenuItem* selectedItem() const;       // null when empty
    int find(const std::string& action) const;  // the first item with that action word (any case), -1 none

    // The window opened: the rows slide in again from the first.
    void restartSlideIn();
    // How many rows a vertical list shows (its top row follows the
    // selection); 0: all.
    void setVisibleRows(int rows) { visibleRows_ = rows; }
    int topRow() const { return top_; }

    // What a step did, for the window to act on.
    struct Step {
        bool moved = false;  // the selection changed: play SELECT, refresh the help text
        int swooshes = 0;    // rows that started sliding in: one SWOOSH each
    };
    // One step of `seconds` with this step's input code (directions move
    // the selection; select and back are the window's).
    Step step(UiCode code, float seconds);
    // Straight to the end of the slide-in (input during the transitions).
    void finishSlideIn();

    float position() const { return position_; }  // the eased highlight row
    // How far row `i` still is from its place, in widths of the widest
    // item (0 in place; 1 or more not in yet).
    float rowShift(int i) const;
    bool slidingIn() const { return revealed_ < float(items_.size()); }
    float pulse() const { return pulse_; }

private:
    bool vertical_;
    std::vector<MenuItem> items_;
    int selected_ = 0;
    float position_ = 0;
    float revealed_ = 0;
    float pulse_ = 1;
    int visibleRows_ = 0, top_ = 0;
    void keepInView();
};

} // namespace frontend
