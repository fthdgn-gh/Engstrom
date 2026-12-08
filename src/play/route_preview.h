#pragma once

// The race list's map (arcade_race's MAP3D element; docs/formats/
// game-modes.md, "The race list's car and map"): the whole city
// (models.dat angel_city) with the selected race's route over it, a yellow
// ribbon (models.dat ui_<location>_gui) that drops onto the city when the
// race is selected, seen by a camera orbiting the route's centre. Lit by
// atmospheres\map.atm.

#include "core/game_files.h"
#include "core/math.h"
#include "gfx/device.h"
#include "scene/prop_model.h"
#include "scene/ui/ui_screen.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace play {

class RoutePreview {
public:
    void setWidescreen(bool on) { widescreen_ = on; }  // the lens, from the next frame
    // `widescreen`: the game's option (the view's lens, scene::viewLens).
    RoutePreview(gfx::Device& device, const std::string& installDir, bool widescreen);
    ~RoutePreview();
    RoutePreview(const RoutePreview&) = delete;
    RoutePreview& operator=(const RoutePreview&) = delete;

    // The selected race's route (its location, e.g. "Engstrom_R1"): shown
    // alone, dropping in; the camera turns about its centre. Its model is
    // read the first time it is selected and kept (a custom race lists
    // dozens of routes: reading them all as the window opened took seconds
    // on a PS Vita).
    void select(const std::string& location);
    // A point of the city instead of a route (the career opening's map:
    // docs/formats/career.md, "The opening"): no route drawn, the camera
    // turning about `pivot` at `turnRate` radians a second, with `zoom`. The
    // orbit's yaw goes on from where it was.
    void orbitPoint(core::Vec3 pivot, float turnRate, float zoom);

    // Moves it on by `seconds` (each frame drawn; the game's per-frame
    // easing is kept as it runs at 60 frames a second).
    void step(float seconds);
    // The view's draw (scene::UiScreen::setView).
    void draw(gfx::Device& device, const scene::UiScreen::ViewRect& rect) const;

private:
    struct Route {
        std::unique_ptr<scene::PropModel> model;
        core::Vec3 centre;  // the camera's pivot
    };
    core::Vec3 orbitCamera() const;              // where the orbit puts the camera now
    const Route* route(const std::string& key);  // made on first use; null if it cannot be

    gfx::Device& device_;
    bool widescreen_ = true;
    core::GameFiles files_;
    std::unique_ptr<scene::PropModel> city_;
    std::map<std::string, Route> routes_;  // by lower-case location
    std::string selected_;
    gfx::Atmosphere light_;
    float drop_ = 0;                 // the route's height above the city, cm
    float turnRate_, zoom_;          // the orbit's turn (rad a second) and the view's zoom
    float yaw_ = 0, pitch_ = -0.8f;  // the orbit's angles
    core::Vec3 pivot_;               // what the orbit turns about
    core::Vec3 eye_;                 // the view's camera, easing to the orbit's
    float viewYaw_ = 0, viewPitch_ = 0;
    bool snap_ = true;  // the next step puts the view straight there
};

} // namespace play
