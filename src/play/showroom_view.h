#pragma once

// The car dealer's purchase view (`carbuy`'s FRAME_CAR3D;
// docs/formats/career.md, "The car dealer"): the car in a showroom (new), a
// second showroom (used) or the scrapyard (Poor), with the room mirrored
// under it, its shadow, and a camera orbiting it. Lit by the scene's
// atmosphere (ui atmospheres). Also the workshop's (`carsel`, "The
// workshop"): the player's car in the garage, no mirror.

#include "assets/car/car_look.h"
#include "core/game_files.h"
#include "core/math.h"
#include "gfx/device.h"
#include "physics/vehicle.h"
#include "scene/car/car_model.h"
#include "scene/prop_model.h"
#include "scene/ui/ui_screen.h"

#include <array>
#include <memory>
#include <string>

namespace play {

class ShowroomView {
public:
    enum class Kind { New, Used, Poor, Garage, Dyno };
    ShowroomView(gfx::Device& device, const std::string& installDir, bool widescreen, Kind kind, const std::string& car,
                 const assets::CarLook& look);
    ~ShowroomView();
    ShowroomView(const ShowroomView&) = delete;
    ShowroomView& operator=(const ShowroomView&) = delete;

    // A saved car's damage drawn on it (each cell 0..20, the grid's order):
    // the game replays it on the model at half (docs/formats/damage.md,
    // "Between races").
    void showDamage(const std::array<float, 256>& cells);
    // Time passes (each frame drawn): the turning, the orbit and the
    // camera's glide, on the game's 1/60 s steps.
    void step(float seconds);
    // The view's draw (scene::UiScreen::setView).
    void draw(gfx::Device& device, const scene::UiScreen::ViewRect& rect) const;

    // The car dressed again (the workshop's styling previews).
    void setLook(const assets::CarLook& look);
    // The orbit held at these angles, its own turning off (stylingmenu's
    // view of the highlighted part); resumeOrbit turns it on again.
    void holdOrbit(float pitch, float yaw);
    void resumeOrbit() { held_ = false; }
    // The right stick this frame (-1..1; the views on screen turn with it).
    static void setStick(float x, float y);
    // A finger's (or the mouse's) drag on a view: across and down, in screen
    // heights; it turns the orbit (a screen height: about half a turn), the
    // turning easing out after it.
    static void drag(float across, float down);
    // Whether a view was drawn at x, y (the UI's pixels) in the last 0.2 s:
    // a finger there turns it.
    static bool turnableAt(float x, float y);
    // The dynamometer's car as its physics has it, on its rollers: its
    // body, its wheels (their suspension, steering and turning), the rollers
    // turning with them.
    void pose(const physics::Vehicle& vehicle, float seconds);

private:
    void tick();
    core::Vec3 orbitEye() const;

    gfx::Device& device_;
    bool widescreen_;
    Kind kind_;
    core::GameFiles files_;
    gfx::TextureId environment_ = 0;  // the atmosphere's Envmap cube (the scene's and the car's reflections)
    std::unique_ptr<scene::PropModel> room_, mirror_, plinth_, shadow_, neon_;
    // A ground mesh stretched to the car: 1.25 x its width, its length.
    core::Mat4 fitted(const scene::PropModel& mesh) const;
    bool neonOn_ = false;
    float neonColour_[4] = {1, 1, 1, 1};
    std::unique_ptr<scene::CarModel> car_;
    gfx::Atmosphere light_;
    core::Vec3 plinthAt_;  // the plinth's own origin (it turns about it)
    float spin_ = 0;       // the car's (and the plinth's) turn, rad
    float yaw_ = 0, pitch_ = 0, yawSpeed_ = 0, pitchSpeed_ = 0;
    float idle_ = 0;  // the auto orbit waits this long after the stick
    core::Vec3 eye_;  // the view's camera, gliding to the orbit's
    float lookYaw_ = 0, lookPitch_ = 0;
    float pending_ = 0;  // time not yet stepped
    std::string installDir_, carName_;
    // The car's own archive, read once: each look change rebuilds the model
    // from it, not from the card.
    std::shared_ptr<const core::ArchiveContents> own_;
    // The dynamometer's: its rollers (front, rear), their turn, the wheels'.
    std::array<std::unique_ptr<scene::PropModel>, 2> rollers_;
    std::array<core::Vec3, 2> rollerAt_{};
    float rollerTurn_ = 0, poseTime_ = 0;
    std::array<float, 4> wheelRoll_{};
    bool held_ = false;
};

} // namespace play
