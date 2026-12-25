#pragma once

// The touch keys of a race (docs/port/touch.md, "Races"): the fingers on
// the screen and the phone's tilt made into the driving actions (STEERING,
// THROTTLE, BRAKE, ...), which input::Actions::feed takes as one more
// binding. A layout per race type comes from config/touch.toml.
//
// Places and sizes are in the proposal's pixels on a screen 540 tall
// (`kLayoutHeight`): x from the edge the key is anchored to (left, right
// or the centre), y from the top. A key nearer an edge than the screen's
// safe area (a phone's camera cutout) moves in by that much.

#include "platform/platform.h"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace input {

struct TouchKey {
    enum class Anchor : uint8_t { Left, Right, Centre };
    enum class Kind : uint8_t {
        Button,  // its actions at their values while a finger is on it
        Pad,     // steering: a finger landing in it is the centre, sliding steers
    };
    std::string name;   // for the log and the tests
    std::string label;  // drawn on it when it has no icon ("GAS"; a "|" breaks the line)
    std::string icon;   // its picture (play::touchIcon: "gas", "brake"...); empty: a box and its label
    Kind kind = Kind::Button;
    Anchor anchor = Anchor::Left;
    float x = 0, y = 0, w = 0, h = 0;  // kLayoutHeight units
    bool round = false;
    std::map<std::string, float> actions;  // action -> value while pressed
    // Its actions only on the frame a finger lands on it (PAUSE, a gear,
    // the camera): a finger kept there gives no more.
    bool once = false;
    // Shown only with this steering ("pad", "buttons"; empty: any).
    std::string steering;
    bool manualGears = false;  // shown only with manual gears
    bool freeRoam = false;     // shown only in free roam (its map)
    bool accent = false;       // drawn in the accent colour (GAS)
};

struct TouchLayout {
    std::string name;
    std::vector<std::string> raceTypes;  // game::RaceSpec::type values it is for
    float padRange = 110;                // a slide this far steers fully
    std::vector<TouchKey> keys;
};

struct TouchSettings {
    float tiltMaxDegrees = 28;        // the phone turned this far: full lock
    float tiltDeadDegrees = 2;        // nearer level than this: straight
    float tiltSmoothSeconds = 0.06f;  // the reading's time constant
    std::vector<TouchLayout> layouts;

    // The layout for a race type: the one naming it, else the first.
    const TouchLayout* layoutFor(const std::string& raceType) const;
};

constexpr float kLayoutHeight = 540.0f;

// config/touch.toml's text; throws core::ParseError on a malformed file.
TouchSettings parseTouchSettings(const std::string& text, const std::string& source);
// The config file's, or none (logged) when it cannot be read.
TouchSettings loadTouchSettings();

enum class TouchSteering : uint8_t { Tilt, Pad, Buttons };
// "tilt", "pad", "buttons"; none for anything else.
std::optional<TouchSteering> touchSteeringNamed(const std::string& name);
const char* touchSteeringName(TouchSteering steering);

class TouchDriving {
public:
    struct Options {
        TouchSteering steering = TouchSteering::Tilt;
        bool manualGears = false;
        bool freeRoam = false;
        float aspect = 16.0f / 9.0f;  // the window's width over height
    };

    // A key as drawn: where (fractions of the window, y down) and whether
    // a finger is on it.
    struct Shown {
        const TouchKey* key = nullptr;
        float x = 0, y = 0, w = 0, h = 0;
        bool pressed = false;
    };

    // This frame's fingers and tilt; `seconds` since the last update.
    void update(const platform::Devices& devices, const TouchLayout& layout, const TouchSettings& settings,
                const Options& options, double seconds);
    // Lets every finger go (the keys hidden: a pause, the race's end).
    void release();

    // The actions this frame's touch gives (Actions::feed).
    const std::map<std::string, float>& actions() const { return actions_; }
    const std::vector<Shown>& shown() const { return shown_; }
    // The steering pad's finger: where it landed and where it is now
    // (fractions of the window), when one is on it.
    bool padHeld() const { return padFinger_.has_value(); }
    float padOriginX() const { return padOrigin_[0]; }
    float padOriginY() const { return padOrigin_[1]; }
    float padNowX() const { return padNow_[0]; }
    float padNowY() const { return padNow_[1]; }
    float steering() const { return steering_; }

    // Whether a key with `steering` and `manualGears` shows.
    static bool visible(const TouchKey& key, const Options& options);
    // The key's place in window fractions for a window `aspect` wide with
    // those safe insets.
    static void place(const TouchKey& key, float aspect, const float safeInsets[4], float& x, float& y, float& w,
                      float& h);

private:
    std::map<std::string, float> actions_;
    std::vector<Shown> shown_;
    std::optional<uint64_t> padFinger_;
    float padOrigin_[2] = {}, padNow_[2] = {};
    float tilt_ = 0;  // smoothed steering from the tilt
    bool tiltStarted_ = false;
    float steering_ = 0;
};

} // namespace input
