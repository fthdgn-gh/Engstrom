#pragma once

// The menus of one window, made from its `Menu` elements (their AddItem and
// AddTexturedItem lines, MenuType, SelectItem): stepped together with the
// window's input as the game does every menu of the top window, and their
// selections kept when the window closes and given back when it opens
// again (docs/formats/front-end.md, "Menus" and "Moves").

#include "assets/frontend/ui_window.h"
#include "frontend/menu.h"
#include "frontend/navigator.h"

#include <functional>
#include <string>
#include <vector>

namespace frontend {

class WindowMenus {
public:
    explicit WindowMenus(const assets::UiWindow& window);

    Menu* find(const std::string& id);  // by element id, any case; null if none
    const std::vector<std::string>& ids() const { return ids_; }

    // The window opened: selections back from `remembered` (or each menu's
    // SelectItem), rows sliding in again.
    void opened(const Navigator& remembered, const std::string& window);
    // The window closes: its selections kept in `remember`.
    void closing(Navigator& remember, const std::string& window) const;

    // A list of bars that follows a text list (the main menu's BACKMENU
    // after its MENU): after every step its selection and position are the
    // leader's, without easing.
    void follow(const std::string& follower, const std::string& leader);
    // The menu `id` follows (a bar list's text list), else `id` itself.
    std::string leaderOf(const std::string& id) const;

    // One step for every menu; the moves and swooshes added up. A menu
    // `shown` says is hidden takes no input (its time still passes).
    Menu::Step step(UiCode code, float seconds, const std::function<bool(const std::string& id)>& shown = {});
    void finishSlideIn();
    bool slidingIn() const;

private:
    std::vector<std::string> ids_;  // as written
    std::vector<Menu> menus_;
    std::vector<int> first_;                                    // SelectItem, 0 when not given
    std::vector<std::pair<std::string, std::string>> follows_;  // follower, leader
};

} // namespace frontend
