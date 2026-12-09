#include "play/front_end_window.h"

#include "core/text.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace play {

FrontEndWindow::FrontEndWindow(gfx::Device& device, const ScreenSettings& settings, const std::string& name,
                               const std::string& layout, bool mods)
    : name_(name) {
    screen_ = std::make_unique<scene::UiScreen>(device, settings.gameDir, layout.empty() ? name : layout, std::string(),
                                                mods);
    if (settings.uiAnchored) screen_->setLayout(scene::UiScreen::Layout::Anchored);
    if (settings.uiScaledText) screen_->setTextSize(scene::UiScreen::TextSize::Scaled);
    menus_ = std::make_unique<frontend::WindowMenus>(screen_->window());
    transitions_ = std::make_unique<frontend::WindowTransitions>(screen_->window());
}

void FrontEndWindow::setMovie(const std::string& id, const std::string& movie) {
    movies_[core::toLower(id)] = movie;
}

void FrontEndWindow::setMovie(const std::string& id, const std::string& movie, bool looped) {
    movies_[core::toLower(id)] = movie;
    looped_[core::toLower(id)] = looped;
}

std::string FrontEndWindow::movie() const {
    for (const assets::UiElement& e : screen_->window().elements) {
        if (core::toLower(e.type) != "movie") continue;
        const auto set = movies_.find(core::toLower(e.id));
        if (set != movies_.end()) return set->second;
        const assets::UiProperty* m = e.find("Movie");
        if (m && !m->values.empty()) return m->values[0];
    }
    return {};
}

bool FrontEndWindow::eraseMenuItem(const std::string& menu, const std::string& action) {
    frontend::Menu* m = menus_->find(menu);
    if (!m) return false;
    std::vector<frontend::MenuItem> items;
    for (const frontend::MenuItem& item : m->items()) {
        if (core::toLower(item.action) != core::toLower(action)) items.push_back(item);
    }
    if (items.size() == m->items().size()) return false;  // none (erased already)
    screen_->eraseMenuItem(menu, action);
    const int selected = m->selected();
    m->setItems(std::move(items));
    m->select(selected);
    return true;
}

void FrontEndWindow::eraseLastMenuItem(const std::string& menu) {
    const frontend::Menu* m = menus_->find(menu);
    if (m && !m->items().empty()) eraseMenuItemAt(menu, m->items().size() - 1);
}

void FrontEndWindow::eraseMenuItemAt(const std::string& menu, size_t index) {
    frontend::Menu* m = menus_->find(menu);
    if (!m || index >= m->items().size()) return;
    screen_->eraseMenuItemAt(menu, index);
    std::vector<frontend::MenuItem> items = m->items();
    items.erase(items.begin() + std::ptrdiff_t(index));
    const int selected = std::min(m->selected(), int(items.size()) - 1);
    m->setItems(std::move(items));
    m->select(std::max(selected, 0));
}

void FrontEndWindow::opened(const frontend::Navigator& navigator) {
    transitions_->restart();
    screen_->restartTickers();
    menus_->opened(navigator, name_);
}

void FrontEndWindow::closing(frontend::Navigator& navigator) const {
    menus_->closing(navigator, name_);
}

frontend::Menu::Step FrontEndWindow::step(frontend::UiCode code, float seconds) {
    if (code != frontend::UiCode::None && transitions_->running()) {
        // Input while transitions run completes them (docs/formats/front-end.md,
        // "Input"); the rows sliding in are part of the menu's drawing and
        // carry on.
        transitions_->finish();
    }
    // A hidden menu takes no input (the decal menu under its colour chart).
    return menus_->step(code, seconds, [this](const std::string& id) { return screen_->visible(id); });
}

void FrontEndWindow::draw(gfx::Device& device, MoviePlayer& movies, float width, float height, float seconds,
                          float frameSeconds) {
    // Each element's transition as it looks now.
    const assets::UiWindow& window = screen_->window();
    std::vector<scene::UiScreen::ElementLook> looks(window.elements.size());
    for (size_t i = 0; i < looks.size(); ++i) {
        const frontend::Transition::Look l = transitions_->look(i);
        looks[i] = {l.dx, l.dy, l.alpha, l.size, l.flash, l.hidden};
    }
    screen_->setLooks(std::move(looks));
    // Each menu's state, and how many rows a vertical list keeps in view
    // below its top row: max(1, trunc(box height / row pitch - 1)).
    for (const assets::UiElement& e : window.elements) {
        if (core::toLower(e.type) != "menu") continue;
        frontend::Menu* menu = menus_->find(e.id);
        if (!menu) continue;
        const assets::UiProperty* ih = e.find("ItemHeight");
        const float itemHeight = ih && !ih->values.empty() ? std::strtof(ih->values[0].c_str(), nullptr) : 0.5f;
        const float pitch = itemHeight * height + 3.0f;
        if (menu->vertical() && pitch > 0.0f) {
            menu->setVisibleRows(std::max(1, int(std::trunc(e.height * height / pitch - 1.0f))));
        }
        // Only a vertical list that is not OptionCentered slides its rows in
        // and swooshes: for row k while top + k x pitch - 1 is above the
        // screen's bottom, top = the box's top less the rows scrolled past
        // (the game's test). Centred and horizontal menus never swoosh.
        if (menu->vertical() && pitch > 0.0f && !e.find("OptionCentered")) {
            const float top = e.y * height - float(menu->topRow()) * pitch;
            menu->setSwooshLimit((height + 1.0f - top) / pitch);
        } else {
            menu->setSwooshLimit(0.0f);
        }
        scene::UiScreen::MenuView view;
        view.selected = menu->selected();
        view.position = menu->position();
        view.revealed = menu->revealed();
        view.top = menu->topRow();
        view.scrolling = menu->scrolling();
        view.captionAlpha = menu->captionAlpha();
        for (const frontend::MenuItem& item : menu->items()) view.disabled.push_back(!item.enabled);
        if (const frontend::MenuItem* item = menu->selectedItem()) view.help = item->help;
        screen_->setMenuView(e.id, std::move(view));
    }
    // Its movies: `Movie <name>`, looped when `Looped` follows.
    for (const assets::UiElement& e : window.elements) {
        if (core::toLower(e.type) != "movie") continue;
        const auto set = movies_.find(core::toLower(e.id));
        const assets::UiProperty* m = e.find("Movie");
        const std::string name = set != movies_.end() ? set->second : m && !m->values.empty() ? m->values[0] : "";
        if (name.empty()) continue;
        const auto loop = looped_.find(core::toLower(e.id));
        const bool looped = loop != looped_.end() ? loop->second : e.find("Looped") != nullptr;
        screen_->setMovieTexture(e.id, movies.play(name, looped) ? movies.texture() : 0);
    }
    screen_->draw(device, width, height, seconds);
    transitions_->advance(frameSeconds);
}

FrontEndWindow::Touched FrontEndWindow::touched(float x, float y,
                                                const std::function<std::string(const std::string&)>& promptAction,
                                                float reach) const {
    Touched out;
    const std::vector<scene::UiScreen::Drawn>& drawn = screen_->drawn();
    // An option's arrow or a slider's minus or plus first (a wide row may
    // lie under it): ui_arrows is a pair beside its row, left or right of
    // its pair.
    for (auto it = drawn.rbegin(); it != drawn.rend(); ++it) {
        const scene::UiScreen::Drawn& d = *it;
        if (d.texture == "ui_arrows" || d.texture == "ui_opts_minus" || d.texture == "ui_opts_plus") {
            const float padX = std::max(0.0f, reach - d.w) * 0.5f, padY = std::max(0.0f, reach - d.h) * 0.5f;
            if (x < d.x - padX || x >= d.x + d.w + padX || y < d.y - padY || y >= d.y + d.h + padY) continue;
            if (!screen_->visible(d.element)) continue;
            const float cy = d.y + d.h * 0.5f;
            out.arrow = d.texture == "ui_opts_minus" ? -1 : 1;
            out.slider = d.texture != "ui_arrows";
            for (const scene::UiScreen::Drawn& o : drawn) {
                if (d.texture != "ui_arrows") break;
                if (&o != &d && o.texture == "ui_arrows" && std::fabs(o.y + o.h * 0.5f - cy) < d.h && o.x > d.x) {
                    out.arrow = -1;  // (its pair is to its right)
                }
            }
            for (const scene::UiScreen::Drawn& r : drawn) {
                if (r.row < 0 || cy < r.y || cy >= r.y + r.h || r.across || !screen_->visible(r.element)) continue;
                const std::string leader = menus_->leaderOf(r.element);
                if (const frontend::Menu* menu = menus_->find(leader)) {
                    out.menu = leader, out.row = r.row, out.selected = menu->selected();
                    break;
                }
            }
            for (const scene::UiScreen::Drawn& b : drawn) {
                if (out.row >= 0) break;
                if (b.button && cy >= b.y && cy < b.y + b.h && screen_->visible(b.element)) {
                    out.button = b.element;
                    break;
                }
            }
            // An options page's arrows sit on the value's line under their
            // button's name: the nearest button just above.
            if (out.row < 0 && out.button.empty()) {
                float nearest = d.h * 3.0f;
                for (const scene::UiScreen::Drawn& b : drawn) {
                    if (!b.button || !screen_->visible(b.element)) continue;
                    const float gap = cy - (b.y + b.h);
                    if (gap >= 0.0f && gap < nearest) {
                        nearest = gap;
                        out.button = b.element;
                    }
                }
            }
            return out;
        }
    }
    for (auto it = drawn.rbegin(); it != drawn.rend(); ++it) {
        const scene::UiScreen::Drawn& d = *it;
        if (d.row >= 0) {
            if (x < d.x || x >= d.x + d.w || y < d.y || y >= d.y + d.h) continue;
            if (!screen_->visible(d.element)) continue;
            const std::string leader = menus_->leaderOf(d.element);
            const frontend::Menu* menu = menus_->find(leader);
            if (!menu) continue;  // (a menu no one steps: the race's)
            out.menu = leader, out.row = d.row, out.across = d.across, out.selected = menu->selected();
            return out;
        }
        // A button: its box, a finger's height at least.
        if (d.button) {
            const float pad = std::max(0.0f, reach - d.h) * 0.5f;
            if (x < d.x || x >= d.x + d.w || y < d.y - pad || y >= d.y + d.h + pad) continue;
            if (!screen_->visible(d.element)) continue;
            out.button = d.element;
            return out;
        }
        // A prompt: its picture, a finger's height at least, and the
        // caption beside it (to its right, about four times its height).
        const std::string action = d.texture.empty() ? std::string() : promptAction(d.texture);
        if (action.empty()) continue;
        const float tall = std::max(d.h, reach), cy = d.y + d.h * 0.5f;
        if (x < d.x - tall * 0.25f || x >= d.x + d.w + tall * 4.0f || y < cy - tall * 0.5f || y >= cy + tall * 0.5f) {
            continue;
        }
        out.action = action;
        return out;
    }
    return out;
}

std::string FrontEndWindow::texturesNear(float y, float reach) const {
    std::string near;
    for (const scene::UiScreen::Drawn& d : screen_->drawn()) {
        if (d.row >= 0 || d.texture.empty() || y < d.y - reach || y >= d.y + d.h + reach) continue;
        near += " " + d.element + "/" + d.texture + "@" + std::to_string(int(d.x)) + "," + std::to_string(int(d.y)) +
                "," + std::to_string(int(d.w)) + "x" + std::to_string(int(d.h));
    }
    return near;
}

} // namespace play
