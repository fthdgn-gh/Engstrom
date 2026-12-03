#pragma once

// The test drive's cut scene seen (`cmscutscene`'s CAR3D;
// docs/formats/career.md, "Test drive"): the Super Speedway's garage
// (`outsidegarage`) with the cars rolling out of it, each on its shadow, lit
// by the window's atmosphere, from the scene's camera.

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
#include <vector>

namespace play {

class TestDriveView {
public:
    struct Car {
        std::string id;  // the car's name (cars\<id>.dat)
        assets::CarLook look;
    };
    TestDriveView(gfx::Device& device, const std::string& installDir, bool widescreen, const std::vector<Car>& cars,
                  const std::string& atmosphere);
    ~TestDriveView();
    TestDriveView(const TestDriveView&) = delete;
    TestDriveView& operator=(const TestDriveView&) = delete;

    // Car `i` as its physics has it this frame (`seconds` long): its body and
    // wheels.
    void pose(int i, const physics::Vehicle& vehicle, float seconds);
    void setCamera(core::Vec3 eye, core::Vec3 lookAt) { eye_ = eye, look_ = lookAt; }
    // The view's draw (scene::UiScreen::setView).
    void draw(gfx::Device& device, const scene::UiScreen::ViewRect& rect) const;

private:
    struct Shown {
        std::unique_ptr<scene::CarModel> model;
        core::Mat4 shadow = core::Mat4::identity();  // its shadow's placement
        std::array<float, 4> roll{};                 // the wheels' turn
        float pending = 0;
    };
    gfx::Device& device_;
    bool widescreen_;
    core::GameFiles files_;
    std::unique_ptr<scene::PropModel> garage_, shadow_;
    std::vector<Shown> cars_;
    gfx::Atmosphere light_;
    gfx::TextureId environment_ = 0;
    core::Vec3 eye_{1800, 75, 2000}, look_{0, 0, 0};
};

} // namespace play
