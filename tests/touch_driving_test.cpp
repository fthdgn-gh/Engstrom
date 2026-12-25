// Tests for input::TouchDriving (docs/port/touch.md, "Races"): fingers on
// the keys and the pad, and the phone's tilt, made into driving actions.

#include "input/touch_driving.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

const char* kLayout = R"(
[tilt]
max-degrees = 30
dead-degrees = 0
smooth-seconds = 0

[[layouts]]
name = "race"
race-types = ["Circuit"]
pad-range = 100
keys = [
    { name = "gas", anchor = "right", x = 0, y = 400, w = 140, h = 140, actions = { THROTTLE = 1 } },
    { name = "burnout", anchor = "right", x = 150, y = 400, w = 100, h = 140, actions = { THROTTLE = 1, BRAKE = 1 } },
    { name = "gear", anchor = "left", x = 0, y = 0, w = 100, h = 100, once = true, manual-gears = true, actions = { GEAR_UP = 1 } },
    { name = "steer", kind = "pad", steering = "pad", anchor = "left", x = 0, y = 300, w = 300, h = 240 },
]
)";

platform::PointerEvent event(platform::PointerEvent::Kind kind, uint64_t id, float x, float y) {
    return {kind, {id, x, y}};
}

float get(const input::TouchDriving& t, const char* action) {
    const auto it = t.actions().find(action);
    return it == t.actions().end() ? 0.0f : it->second;
}

} // namespace

int main() {
    const input::TouchSettings settings = input::parseTouchSettings(kLayout, "test");
    const input::TouchLayout& layout = *settings.layoutFor("Circuit");
    check(settings.layoutFor("Sprint") == &layout, "a race type no layout names: the first layout");

    // A 2:1 window, 1080 units wide: the right edge's keys at x 1 - w / 1080.
    input::TouchDriving::Options pad;
    pad.steering = input::TouchSteering::Pad;
    pad.aspect = 2.0f;
    const float none[4] = {};
    float x, y, w, h;
    input::TouchDriving::place(layout.keys[0], 2.0f, none, x, y, w, h);
    check(std::fabs(x - (1.0f - 140.0f / 1080.0f)) < 1e-5f && std::fabs(y - 400.0f / 540.0f) < 1e-5f,
          "a right-anchored key at the right edge, in height units");
    const float cutout[4] = {0.05f, 0, 0, 0};
    input::TouchDriving::place(layout.keys[2], 2.0f, cutout, x, y, w, h);
    check(std::fabs(x - 0.05f) < 1e-5f, "a left key moves in by the safe area");

    // The gas held: THROTTLE; a finger on BURNOUT gives the gas and the brake.
    {
        input::TouchDriving t;
        platform::Devices d;
        d.pointers = {{1, 0.95f, 0.9f}, {2, 0.82f, 0.9f}};
        d.pointerEvents = {event(platform::PointerEvent::Kind::Down, 1, 0.95f, 0.9f),
                           event(platform::PointerEvent::Kind::Down, 2, 0.82f, 0.9f)};
        t.update(d, layout, settings, pad, 1.0 / 60);
        check(get(t, "THROTTLE") == 1.0f && get(t, "BRAKE") == 1.0f, "GAS and BURNOUT: throttle and brake");
    }

    // The pad: the landing point is the centre; half the range is half lock;
    // the finger keeps the pad when it slides over a key.
    {
        input::TouchDriving t;
        platform::Devices d;
        d.pointers = {{7, 0.1f, 0.8f}};
        d.pointerEvents = {event(platform::PointerEvent::Kind::Down, 7, 0.1f, 0.8f)};
        t.update(d, layout, settings, pad, 1.0 / 60);
        check(t.padHeld() && get(t, "STEERING") == 0.0f, "a finger on the pad: held, straight");
        const float half = 50.0f / 1080.0f;
        d.pointers = {{7, 0.1f + half, 0.8f}};
        d.pointerEvents = {event(platform::PointerEvent::Kind::Move, 7, 0.1f + half, 0.8f)};
        t.update(d, layout, settings, pad, 1.0 / 60);
        check(std::fabs(get(t, "STEERING") - 0.5f) < 1e-3f, "slid half the range right: half lock right");
        d.pointers = {{7, 0.95f, 0.9f}};
        d.pointerEvents = {event(platform::PointerEvent::Kind::Move, 7, 0.95f, 0.9f)};
        t.update(d, layout, settings, pad, 1.0 / 60);
        check(get(t, "STEERING") == 1.0f && get(t, "THROTTLE") == 0.0f, "the pad's finger over GAS: still steering");
        d.pointers.clear();
        d.pointerEvents = {event(platform::PointerEvent::Kind::Up, 7, 0.95f, 0.9f)};
        t.update(d, layout, settings, pad, 1.0 / 60);
        check(!t.padHeld() && get(t, "STEERING") == 0.0f, "let go: straight");
    }

    // A `once` key: only the frame the finger lands; manual gears only.
    {
        input::TouchDriving::Options manual = pad;
        manual.manualGears = true;
        input::TouchDriving t;
        platform::Devices d;
        d.pointers = {{3, 0.02f, 0.05f}};
        d.pointerEvents = {event(platform::PointerEvent::Kind::Down, 3, 0.02f, 0.05f)};
        t.update(d, layout, settings, manual, 1.0 / 60);
        const bool first = get(t, "GEAR_UP") == 1.0f;
        d.pointerEvents.clear();
        t.update(d, layout, settings, manual, 1.0 / 60);
        check(first && get(t, "GEAR_UP") == 0.0f, "GEAR UP once per landing");
        d.pointerEvents = {event(platform::PointerEvent::Kind::Down, 4, 0.02f, 0.05f)};
        d.pointers = {{4, 0.02f, 0.05f}};
        t.update(d, layout, settings, pad, 1.0 / 60);
        check(get(t, "GEAR_UP") == 0.0f, "with auto gears: no gear key");
    }
    // Free roam's map key: there only.
    {
        input::TouchKey map;
        map.freeRoam = true;
        input::TouchDriving::Options roam = pad;
        roam.freeRoam = true;
        check(input::TouchDriving::visible(map, roam) && !input::TouchDriving::visible(map, pad),
              "the map key shows in free roam only");
    }

    // Tilt: the phone's right side down steers right, 15 of 30 degrees half
    // lock; no accelerometer: the pad instead.
    {
        input::TouchDriving::Options tilt = pad;
        tilt.steering = input::TouchSteering::Tilt;
        input::TouchDriving t;
        platform::Devices d;
        d.tilt = true;
        const float a = 15.0f * 3.14159265f / 180.0f;
        d.up[0] = -std::sin(a), d.up[1] = std::cos(a), d.up[2] = 0;
        t.update(d, layout, settings, tilt, 1.0 / 60);
        check(std::fabs(get(t, "STEERING") - 0.5f) < 1e-3f, "tilted 15 degrees right: half lock right");
        bool padShown = false;
        for (const auto& s : t.shown()) padShown = padShown || s.key->kind == input::TouchKey::Kind::Pad;
        check(!padShown, "tilt: no pad");
        d.tilt = false;
        t.update(d, layout, settings, tilt, 1.0 / 60);
        padShown = false;
        for (const auto& s : t.shown()) padShown = padShown || s.key->kind == input::TouchKey::Kind::Pad;
        check(padShown, "no accelerometer: the pad");
    }

    std::printf("%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
