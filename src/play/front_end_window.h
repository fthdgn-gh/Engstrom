#pragma once

// One front-end window as the game shows it: its .ui file drawn by
// scene::UiScreen, its transitions (frontend::WindowTransitions) and its
// menus (frontend::WindowMenus) stepped by the front end
// (docs/formats/front-end.md).

#include "frontend/navigator.h"
#include "frontend/window_menus.h"
#include "frontend/window_transitions.h"
#include "play/screen_settings.h"
#include "scene/ui/ui_screen.h"

#include <memory>
#include <string>

namespace play {

class FrontEndWindow {
public:
    FrontEndWindow(gfx::Device& device, const ScreenSettings& settings, const std::string& name);

    const std::string& name() const { return name_; }
    scene::UiScreen& screen() { return *screen_; }
    frontend::WindowMenus& menus() { return *menus_; }
    frontend::WindowTransitions& transitions() { return *transitions_; }

    // The window opened: its transitions play from the start, its menus get
    // their selections back and slide in again.
    void opened(const frontend::Navigator& navigator);
    // It closes: its menus' selections are kept.
    void closing(frontend::Navigator& navigator) const;

    // One step of the top window: input while transitions run completes
    // them (and is still acted on); the menus move.
    frontend::Menu::Step step(frontend::UiCode code, float seconds);

    // Draws it over the frame; its transitions advance as it is drawn.
    void draw(gfx::Device& device, float width, float height, float seconds, float frameSeconds);

private:
    std::string name_;
    std::unique_ptr<scene::UiScreen> screen_;
    std::unique_ptr<frontend::WindowMenus> menus_;
    std::unique_ptr<frontend::WindowTransitions> transitions_;
};

} // namespace play
