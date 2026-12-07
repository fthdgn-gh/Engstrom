#include "frontend/window_menus.h"

#include "core/text.h"

#include <cstdlib>

namespace frontend {

namespace {

int integer(const std::string& s) {
    return std::atoi(s.c_str());
}
float number(const std::string& s) {
    return std::strtof(s.c_str(), nullptr);
}

// The item from `values` starting at `at`: caption line, value, action word,
// help line (ui-windows.md, element types: Menu).
MenuItem itemFrom(const std::vector<std::string>& values, size_t at) {
    MenuItem item;
    if (at < values.size()) item.caption = values[at];
    if (at + 1 < values.size()) item.value = number(values[at + 1]);
    if (at + 2 < values.size()) item.action = values[at + 2];
    if (at + 3 < values.size()) item.help = integer(values[at + 3]);
    return item;
}

} // namespace

WindowMenus::WindowMenus(const assets::UiWindow& window) {
    for (const assets::UiElement& e : window.elements) {
        if (core::toLower(e.type) != "menu") continue;
        const assets::UiProperty* type = e.find("MenuType");
        const bool horizontal = type && !type->values.empty() && core::toLower(type->values[0]) == "horizontal";
        Menu menu(!horizontal);
        std::vector<MenuItem> items;
        int first = 0;
        for (const assets::UiProperty& p : e.properties) {
            const std::string key = core::toLower(p.key);
            if (key == "additem") items.push_back(itemFrom(p.values, 0));
            if (key == "addtextureditem") items.push_back(itemFrom(p.values, 2));  // after its two textures
            if (key == "selectitem" && !p.values.empty()) first = integer(p.values[0]);
        }
        menu.setItems(std::move(items));
        menu.select(first);
        ids_.push_back(e.id);
        menus_.push_back(std::move(menu));
        first_.push_back(first);
    }
}

Menu* WindowMenus::find(const std::string& id) {
    const std::string want = core::toLower(id);
    for (size_t i = 0; i < ids_.size(); ++i) {
        if (core::toLower(ids_[i]) == want) return &menus_[i];
    }
    return nullptr;
}

void WindowMenus::opened(const Navigator& remembered, const std::string& window) {
    for (size_t i = 0; i < menus_.size(); ++i) {
        menus_[i].select(remembered.recall(window, ids_[i], first_[i]));
        menus_[i].restartSlideIn();
    }
}

void WindowMenus::closing(Navigator& remember, const std::string& window) const {
    for (size_t i = 0; i < menus_.size(); ++i) remember.remember(window, ids_[i], menus_[i].selected());
}

std::string WindowMenus::leaderOf(const std::string& id) const {
    for (const auto& [follower, leader] : follows_) {
        if (core::toLower(follower) == core::toLower(id)) return leader;
    }
    return id;
}

void WindowMenus::follow(const std::string& follower, const std::string& leader) {
    follows_.emplace_back(follower, leader);
}

Menu::Step WindowMenus::step(UiCode code, float seconds, const std::function<bool(const std::string&)>& shown) {
    Menu::Step total;
    for (size_t i = 0; i < menus_.size(); ++i) {
        Menu& m = menus_[i];
        const bool takes = !shown || shown(ids_[i]);
        const Menu::Step s = m.step(takes ? code : UiCode::None, seconds);
        total.moved = total.moved || s.moved;
        total.swooshes += s.swooshes;
    }
    for (const auto& [follower, leader] : follows_) {
        Menu* f = find(follower);
        const Menu* l = find(leader);
        if (f && l) f->follow(l->selected());
    }
    return total;
}

void WindowMenus::finishSlideIn() {
    for (Menu& m : menus_) m.finishSlideIn();
}

bool WindowMenus::slidingIn() const {
    for (const Menu& m : menus_) {
        if (m.slidingIn()) return true;
    }
    return false;
}

} // namespace frontend
