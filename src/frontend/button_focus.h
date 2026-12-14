#pragma once

// Focus among a window's Button elements (docs/formats/front-end.md,
// "Buttons"): each names its neighbours (`UpButton`, `DownButton`,
// `LeftButton`, `RightButton`); a direction moves the focus to the one named
// for it, if there is one and it is shown, else nothing happens (a hidden
// neighbour is not skipped over). The window's code may hide buttons and
// rewire neighbours (the options pages do). Pure state: the window draws
// the focused button highlighted.

#include "assets/frontend/ui_window.h"
#include "frontend/ui_input.h"

#include <map>
#include <string>
#include <vector>

namespace frontend {

class ButtonFocus {
public:
    explicit ButtonFocus(const assets::UiWindow& window);
    ~ButtonFocus();
    ButtonFocus(const ButtonFocus&) = delete;
    ButtonFocus& operator=(const ButtonFocus&) = delete;

    // The focus last made for that window and still alive (a touch on a
    // button focuses it), else null.
    static ButtonFocus* of(const assets::UiWindow& window);

    // The focused button's id as the file writes it; empty when none.
    const std::string& focused() const { return focused_; }
    bool focused(const std::string& id) const;  // any case
    bool shown(const std::string& id) const;    // a button of its, not hidden (any case)
    void focus(const std::string& id);          // any case; unknown ids are ignored
    // A pointer on button `id`: the next step() moves the focus there (and
    // says it moved, so the window shows it and plays its sound as for a
    // key) instead of following that step's direction.
    void request(const std::string& id);
    bool requested() const { return !requested_.empty(); }
    void setHidden(const std::string& id, bool hidden);
    // The button `id` now moves to `to` on `direction` (Up, Down, Left, Right).
    void setNeighbour(const std::string& id, UiCode direction, const std::string& to);

    // UP, DOWN, LEFT or RIGHT: true when the focus moved.
    bool step(UiCode code);

    const std::vector<std::string>& buttons() const { return order_; }  // in the file's order

private:
    struct Button {
        std::string id;
        std::map<UiCode, std::string> next;  // lower-case ids
        bool hidden = false;
    };
    Button* find(const std::string& id);

    std::map<std::string, Button> buttons_;  // by lower-case id
    std::vector<std::string> order_;
    std::string focused_;
    std::string requested_;  // request()'s button, until the next step
};

} // namespace frontend
