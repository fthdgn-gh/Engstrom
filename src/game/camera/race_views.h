#pragma once

// The views CHANGE_CAMERA steps through in a race: the game's three (near,
// far, in-car) and those a mod's config/cameras.toml adds.
// docs/port/camera-views.md. Units: centimetres, the car's frame (x right,
// y up, z ahead); angles in radians.

#include "core/math.h"

#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace game {

struct RaceView {
    std::string id;                                            // lower case: "near", "far", "in-car", a mod's own
    bool onCar = false;                                        // fixed to the car; else it trails it
    core::Vec3 place;                                          // the camera's
    core::Vec3 splitPlace;                                     // a trailing one's in split screen
    core::Vec3 back;                                           // one on the car: its place looking back
    std::map<std::string, core::Vec3, std::less<>> carPlaces;  // ... its place on some cars, by lower-case id
    float tilt = 0;                                            // one on the car: > 0 looks up
    bool showsCar = true;                                      // its own car is drawn

    core::Vec3 placeOn(std::string_view car) const;
};

struct RaceViews {
    std::vector<RaceView> cycle;  // in CHANGE_CAMERA's order; never empty
    float fieldOfView = 1;        // the lens at rest, 1 the game's (withFieldOfView)

    // The game's own.
    static RaceViews standard();
    // A camera's lens scale (game::CameraLens) with the field of view: the
    // same amount wider or narrower at any zoom.
    float withFieldOfView(float lensScale) const;
};
// Adds one file's views. Throws core::ParseError naming the line.
void addRaceViews(RaceViews& views, const std::string& text, const std::string& source);
// The game's with every mod's file; one that cannot be read is logged and left out.
RaceViews readRaceViews();

} // namespace game
