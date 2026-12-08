#pragma once

// A race's touch keys (docs/port/touch.md, "Races"): shown while touch is
// the device in use (a finger on the screen; a key or a pad's button hides
// them again), their fingers and the phone's tilt fed to player 1's
// actions (input::TouchDriving), drawn over the race in the side strips.

#include "gfx/device.h"
#include "input/touch_driving.h"

#include <map>
#include <string>
#include <vector>

namespace input {
class Actions;
}
namespace scene {
class UiScreen;
}

namespace play {

class TouchKeys {
public:
    struct Options {
        input::TouchSteering steering = input::TouchSteering::Tilt;
        bool manualGears = false;
    };

    // The layout for `raceType` (game::RaceSpec::type); none when
    // config/touch.toml gives no layouts.
    TouchKeys(gfx::Device& device, const std::string& raceType, const Options& options);
    ~TouchKeys();
    TouchKeys(const TouchKeys&) = delete;
    TouchKeys& operator=(const TouchKeys&) = delete;

    // A frame: whether touch is in use, and while `driving` (the race live,
    // not paused) the keys' actions fed to `actions` (player 1's DRIVER1).
    void update(const platform::Devices& devices, double seconds, bool driving, input::Actions& actions);
    // Shown: touch in use while driving.
    bool shown() const { return shown_; }
    // Over the frame (a window `width` x `height` pixels); the labels in
    // `text`'s fonts.
    void draw(scene::UiScreen& text, float width, float height);

private:
    void trackDevice(const platform::Devices& devices);
    void fill(float x, float y, float w, float h, bool round, const float rgba[4], gfx::TextureId texture = 0);

    gfx::Device& device_;
    input::TouchSettings settings_;
    const input::TouchLayout* layout_ = nullptr;
    input::TouchDriving::Options options_;
    input::TouchDriving driving_;
    gfx::MeshId square_ = 0, disc_ = 0;
    std::map<std::string, gfx::TextureId> icons_;  // the layout's pictures by name (0: none drawn)
    bool inUse_ = false, shown_ = false, first_ = true;
    float aspect_ = 16.0f / 9.0f;
    std::vector<bool> keys_, buttons_, axes_;  // last frame's, to see new presses
};

} // namespace play
