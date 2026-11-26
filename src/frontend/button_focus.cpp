#include "frontend/button_focus.h"

#include "core/text.h"

namespace frontend {

ButtonFocus::ButtonFocus(const assets::UiWindow& window) {
    const std::pair<const char*, UiCode> keys[] = {{"upbutton", UiCode::Up},
                                                   {"downbutton", UiCode::Down},
                                                   {"leftbutton", UiCode::Left},
                                                   {"rightbutton", UiCode::Right}};
    std::string highlighted;
    for (const assets::UiElement& e : window.elements) {
        if (core::toLower(e.type) != "button") continue;
        Button b;
        b.id = e.id;
        for (const auto& [key, code] : keys) {
            const assets::UiProperty* p = e.find(key);
            if (p && !p->values.empty()) b.next[code] = core::toLower(p->values[0]);
        }
        if (highlighted.empty() && e.find("Highlight")) highlighted = e.id;
        order_.push_back(e.id);
        buttons_[core::toLower(e.id)] = b;
    }
    // The first focus: the button the file highlights, else the first.
    focused_ = !highlighted.empty() ? highlighted : order_.empty() ? std::string() : order_.front();
}

ButtonFocus::Button* ButtonFocus::find(const std::string& id) {
    const auto it = buttons_.find(core::toLower(id));
    return it == buttons_.end() ? nullptr : &it->second;
}

bool ButtonFocus::focused(const std::string& id) const {
    return !focused_.empty() && core::toLower(focused_) == core::toLower(id);
}

void ButtonFocus::focus(const std::string& id) {
    if (const Button* b = find(id)) focused_ = b->id;
}

void ButtonFocus::setHidden(const std::string& id, bool hidden) {
    if (Button* b = find(id)) b->hidden = hidden;
}

void ButtonFocus::setNeighbour(const std::string& id, UiCode direction, const std::string& to) {
    if (Button* b = find(id)) b->next[direction] = core::toLower(to);
}

bool ButtonFocus::step(UiCode code) {
    if (code != UiCode::Up && code != UiCode::Down && code != UiCode::Left && code != UiCode::Right) return false;
    Button* current = find(focused_);
    if (!current) return false;
    const auto next = current->next.find(code);
    if (next == current->next.end()) return false;
    const Button* to = find(next->second);
    if (!to || to->hidden) return false;
    focused_ = to->id;
    return true;
}

} // namespace frontend
