#pragma once

// The career's city map (`CMSRespect`'s MAP3D; docs/formats/career.md, "The
// city map"): the city, its nine districts lifted over it and tinted by the
// respect of the crew that holds each, and a camera orbiting the whole city
// (the overview) or one crew's district.

#include "core/game_files.h"
#include "core/math.h"
#include "gfx/device.h"
#include "scene/prop_model.h"
#include "scene/ui/ui_screen.h"

#include <array>
#include <memory>
#include <string>

namespace play {

class CityMapView {
public:
    CityMapView(gfx::Device& device, const std::string& installDir, bool widescreen);
    ~CityMapView();
    CityMapView(const CityMapView&) = delete;
    CityMapView& operator=(const CityMapView&) = delete;

    // District k's tint (0xAARRGGBB).
    void setTint(int district, uint32_t argb);
    // The view: 0 the overview (every district shown), 1..8 a crew's (only
    // its district).
    void show(int view);

    void step(float seconds);
    void draw(gfx::Device& device, const scene::UiScreen::ViewRect& rect) const;

private:
    static constexpr int kDistricts = 9;
    core::Vec3 orbitEye() const;

    gfx::Device& device_;
    bool widescreen_;
    core::GameFiles files_;
    std::unique_ptr<scene::PropModel> city_;
    std::array<std::unique_ptr<scene::PropModel>, kDistricts> districts_;
    std::array<std::array<float, 4>, kDistricts> tints_{};
    gfx::Atmosphere light_;
    int view_ = 0;
    float distance_ = 400000.0f;
    core::Vec3 pivot_, target_;
    float yaw_ = -1.57f, pitch_ = -0.4f;
    core::Vec3 eye_;
    bool snap_ = true;
    float pending_ = 0;
};

} // namespace play
