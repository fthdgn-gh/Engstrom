#pragma once

// One front-end window as the game shows it: its .ui file drawn by
// scene::UiScreen, its transitions (frontend::WindowTransitions) and its
// menus (frontend::WindowMenus) stepped by the front end
// (docs/formats/front-end.md).

#include "frontend/navigator.h"
#include "frontend/window_menus.h"
#include "frontend/window_transitions.h"
#include "play/movie_player.h"
#include "play/screen_settings.h"
#include "scene/ui/ui_screen.h"

#include <map>
#include <memory>
#include <string>

namespace play {

class FrontEndWindow {
public:
    // `layout`: the ui.dat window it is drawn from, when not its own name (a
    // page of the port's laid out from one of the game's).
    FrontEndWindow(gfx::Device& device, const ScreenSettings& settings, const std::string& name,
                   const std::string& layout = {});

    const std::string& name() const { return name_; }
    scene::UiScreen& screen() { return *screen_; }
    frontend::WindowMenus& menus() { return *menus_; }
    frontend::WindowTransitions& transitions() { return *transitions_; }
    // A Movie element's movie when the window's code names it (the intro's).
    void setMovie(const std::string& id, const std::string& movie);
    // The same, looped or not whatever the element says (the window's code sets it).
    void setMovie(const std::string& id, const std::string& movie, bool looped);
    // The movie the window plays (its first Movie element's); empty: none.
    std::string movie() const;
    // Takes the items with `action` out of menu `menu`: from the drawing and
    // from the menu's rows (the game's code erases items it does not offer).
    // False when it has none (erased already, as the window opened before).
    bool eraseMenuItem(const std::string& menu, const std::string& action);
    // The same for a list's last row (a bar list that follows a text list).
    void eraseLastMenuItem(const std::string& menu);
    // The same for the row at `index`.
    void eraseMenuItemAt(const std::string& menu, size_t index);

    // The window opened: its transitions play from the start, its menus get
    // their selections back and slide in again.
    void opened(const frontend::Navigator& navigator);
    // It closes: its menus' selections are kept.
    void closing(frontend::Navigator& navigator) const;

    // One step of the top window: input while transitions run completes
    // them (and is still acted on); the menus move.
    frontend::Menu::Step step(frontend::UiCode code, float seconds);

    // Draws it over the frame; its transitions advance as it is drawn. Its
    // Movie elements play through `movies` (one movie at a time: the last
    // window drawn with one wins).
    void draw(gfx::Device& device, MoviePlayer& movies, float width, float height, float seconds, float frameSeconds);

private:
    std::string name_;
    std::unique_ptr<scene::UiScreen> screen_;
    std::unique_ptr<frontend::WindowMenus> menus_;
    std::unique_ptr<frontend::WindowTransitions> transitions_;
    std::map<std::string, std::string> movies_;  // by lower-case element id
    std::map<std::string, bool> looped_;         // set by the code, by element
};

} // namespace play
