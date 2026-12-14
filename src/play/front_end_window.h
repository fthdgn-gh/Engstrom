#pragma once

// One front-end window as the game shows it: its .ui file drawn by
// scene::UiScreen, its transitions (frontend::WindowTransitions) and its
// menus (frontend::WindowMenus) stepped by the front end
// (docs/formats/front-end.md).

#include "frontend/navigator.h"
#include "frontend/ui_input.h"
#include "frontend/window_menus.h"
#include "frontend/window_transitions.h"
#include "play/movie_player.h"
#include "play/screen_settings.h"
#include "scene/ui/ui_screen.h"

#include <functional>
#include <map>
#include <memory>
#include <string>

namespace play {

class FrontEndWindow {
public:
    // `layout`: the ui.dat window it is drawn from, when not its own name (a
    // page of the port's laid out from one of the game's); `mods` false: the
    // game's own files only (the MODS screen's windows).
    FrontEndWindow(gfx::Device& device, const ScreenSettings& settings, const std::string& name,
                   const std::string& layout = {}, bool mods = true);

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

    // What a touch at x, y (in the pixels it was last drawn at) is on: the
    // topmost menu row or key prompt there (docs/port/touch.md).
    struct Touched {
        std::string menu;     // a row's menu (a bar list's leader); "" none
        int row = -1;         // ... its row
        bool across = false;  // ... a horizontal menu's
        int selected = -1;    // ... the menu's selected row
        std::string action;   // a prompt's UI action (SELECT, BACK...); "" none
        int arrow = 0;        // an option's arrow, a slider's -/+: -1 left, 1 right (its row
                              // above, -1 if none at its height, or its button below)
        bool slider = false;  // ... a slider's -/+ (it moves while held)
        std::string button;   // a Button element touched (or the arrow's at its height); "" none
        bool valueRow = false;  // ... one whose value arrows or a slider step (a tap takes it, no SELECT)
        std::string bar;        // a bar (a meter, a slider) touched; "" none
        float barFrom = 0, barTo = 0;  // ... its value's track (pixels: 0 at barFrom, 1 at barTo)
        float barTop = 0, barBottom = 0;  // ... a colour chart's rows (0: a bar)
    };
    // `promptAction`: the UI action of a prompt texture ("" none);
    // `reach`: how tall a prompt is to a finger at least (pixels).
    Touched touched(float x, float y, const std::function<std::string(const std::string&)>& promptAction,
                    float reach) const;
    // What a tap (or a click) on `t` does (docs/port/touch.md, "Menus"):
    // a value's arrow steps it (its row or button taken first); a row or a
    // button not taken yet is taken and then chosen (`selectLater`: once
    // the window has shown it), one whose value arrows step only taken; the
    // taken row or button is chosen; a prompt is its key.
    struct PointerOutcome {
        frontend::UiKeys keys;     // for this step
        bool moved = false;        // a row was taken (play SELECT)
        bool selectLater = false;  // SELECT once drawn, if the row or button is still the one taken
        std::string menu;          // ... that row's menu
        int row = -1;
        std::string button;        // ... or that button
        int hold = 0;              // a slider's - or +: held that way a moment
    };
    PointerOutcome tap(const Touched& t);
    // The mouse over `t`: its row or button taken (nothing chosen). True
    // when a row was taken (play SELECT; a button's window plays its own).
    bool hover(const Touched& t);
    // Whether the row or button a later SELECT was for is still the one taken.
    bool stillTaken(const PointerOutcome& o) const;

    // A finger (or the mouse's button) down on a bar: its row or button
    // taken and the bar held, its value where the finger is; while held,
    // the finger moves it. A colour chart the same, its cell where the
    // finger is. False: no bar there (the press is a tap's or a swipe's).
    // The page's code takes the value (takeBarValue, takeChartPoint).
    bool pressBar(const Touched& t, float x, float y);
    // True when a bar's value moved to another of its tenths (a tick to
    // hear).
    bool dragBar(float x, float y);
    void releaseBar() { grabbed_.clear(); }
    bool barHeld() const { return !grabbed_.empty(); }
    // The value a finger gave bar `id` since asked last: into `value`.
    bool takeBarValue(const std::string& id, float& value);
    // The place a finger gave chart `id` since asked last: across and down
    // it, 0..1 each.
    bool takeChartPoint(const std::string& id, float& across, float& down);

    // The textures drawn within `reach` of height y, as "element/texture@x,y,wxh"
    // (for the log, when a touch finds nothing).
    std::string texturesNear(float y, float reach) const;

private:
    std::string name_;
    std::unique_ptr<scene::UiScreen> screen_;
    std::unique_ptr<frontend::WindowMenus> menus_;
    std::unique_ptr<frontend::WindowTransitions> transitions_;
    std::map<std::string, std::string> movies_;  // by lower-case element id
    std::map<std::string, bool> looped_;         // set by the code, by element
    std::string grabbed_;                        // the bar a finger holds; "" none
    float grabFrom_ = 0, grabTo_ = 0;            // ... its track
    float grabTop_ = 0, grabBottom_ = 0;         // ... a chart's rows (0: a bar)
    std::map<std::string, float> barValues_;     // values given by fingers, not taken yet
    float lastBar_ = -1.0f;                      // the held bar's value given last
    std::map<std::string, std::pair<float, float>> chartPoints_;  // the same, charts'
};

} // namespace play
