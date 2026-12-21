#pragma once

// The race list's turntable (arcade_race's CAR3D element; docs/formats/
// game-modes.md, "The race list's car and map"): the race's car, from the
// menus' copy of it (cars/<car>_ui.dat), turning on the spot over a soft
// white disc (models.dat arcade_shadow) with its reflection under it, its
// neon glowing on the disc when fitted. A new car fades the view to black
// first (the window's FADEBOX), then comes in. Lit by
// atmospheres\arcadecars.atm.

#include "assets/car/car_look.h"
#include "core/game_files.h"
#include "core/jobs.h"
#include "core/math.h"
#include "gfx/device.h"
#include "scene/car/car_model.h"
#include "scene/prop_model.h"
#include "scene/ui/ui_screen.h"

#include <memory>
#include <optional>
#include <random>
#include <string>

namespace play {

class TurntableView {
public:
    void setWidescreen(bool on) { widescreen_ = on; }  // the lens, from the next frame
    // How a screen shows its car. The defaults are the race list's; the
    // game's angles turn the other way from core::Mat4::rotationY's, so
    // they are given negated.
    struct Style {
        float startYaw = -2.64f;       // rad, as a car comes in
        float spin = -0.4f;            // rad a second
        core::Vec3 eye{0, 180, -760};  // cm, looking at (0, 20, 0)
        float zoom = 0.6f;             // the lens (scene::viewLens)
        bool mirror = true;            // the car's reflection in the floor (the game's own switch)
        bool disc = true;              // the white disc under the car
        bool neon = true;              // a fitted neon's glow under it (the game's flag of its own)
        // Not the game's: a still picture's (the Challenge Series').
        core::Vec3 lookAt{0, 20, 0};
        float tilt = 0;              // rad, the camera rolled
        bool shadow = false;         // a soft dark patch under the car
        bool lights = false;         // its headlights and tail lamps on
        bool driveIn = false;        // it drives into its place as it comes in, not fading from black
        std::optional<float> steer;  // rad, the front wheels; none: drawn at random
    };
    // `widescreen`: the game's option (the view's lens, scene::viewLens).
    TurntableView(gfx::Device& device, const std::string& installDir, bool widescreen);
    TurntableView(gfx::Device& device, const std::string& installDir, bool widescreen, const Style& style);
    ~TurntableView();
    TurntableView(const TurntableView&) = delete;
    TurntableView& operator=(const TurntableView&) = delete;

    // The car to show (a car id and how it is dressed): the view fades out,
    // the car is swapped in, the view fades in again.
    void show(const std::string& car, const assets::CarLook& look);
    // ...shown another way from when it comes in. (What the view is made
    // with, its mirror, disc and neon, stays.)
    void show(const std::string& car, const assets::CarLook& look, const Style& style);
    // The window opened again: the view starts from its first fade and the
    // car comes in again.
    void restart();

    // Moves it on by `seconds` (each frame drawn).
    void step(float seconds);
    // How much of the view shows, 0..1: the window's FADEBOX covers it by
    // 1 - this.
    float visibility() const { return visibility_; }
    // A car asked for is still to come in.
    bool loading() const { return wanted_.has_value(); }

    // The view's draw (scene::UiScreen::setView).
    void draw(gfx::Device& device, const scene::UiScreen::ViewRect& rect) const;

private:
    void read();
    void install();
    void place();
    void makeShadow();

    gfx::Device& device_;
    bool widescreen_ = true;
    Style style_;
    std::string installDir_;
    core::GameFiles files_;           // models.dat, mesh.dat, the textures
    gfx::TextureId environment_ = 0;  // the atmosphere's Envmap cube
    std::unique_ptr<scene::CarModel> car_;
    std::unique_ptr<scene::PropModel> disc_, neon_;
    gfx::MeshId shadowMesh_ = 0;  // Style::shadow: a unit quad on the ground
    gfx::TextureId shadowTexture_ = 0;
    bool hasNeon_ = false;
    float neonColour_[4] = {1, 1, 1, 1};
    core::Mat4 neonFit_ = core::Mat4::identity();  // the neon's quad over the car's footprint
    gfx::Atmosphere light_;
    struct Wanted {
        std::string car;
        assets::CarLook look;
        std::optional<Style> style;
    };
    std::optional<Wanted> wanted_;  // a car waiting to come in
    // A car's own archive read on a job (scene::CarModel::readAhead) while
    // the view fades out: the read is most of a load on a console's card.
    // One at a time; a car chosen meanwhile is read after it.
    struct Reading {
        std::string car;
        std::shared_ptr<const core::ArchiveContents> contents;  // the job's
        core::Jobs::Ticket ticket;                              // (destroyed first: waits for the job)
    };
    std::unique_ptr<Reading> reading_;
    float visibility_ = 0.6f;  // as the window opens
    float yaw_ = 0;
    std::minstd_rand random_;
};

} // namespace play
