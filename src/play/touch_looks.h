#pragma once

// The race's touch keys' looks (docs/port/touch.md, "Looks"): each key
// drawn as layers (its plate, rim, glow, picture...), painted once from
// shapes when the race starts, tinted as they are drawn: the HUD's colours
// (the car's, docs/formats/car-defs.md "HUD colours") come in then, so the
// keys follow the garage's choice.
//   JUICED: the game's HUD (slanted panels like its readouts' boxes, discs
//     like its map, white keycaps like its menus' prompts), in the HUD's
//     panel and text colours; pressed, the panel lights up.
//   NEON: smoked glass and neon pictures (lime GAS, red BRAKE, magenta
//     boost, the rest in the HUD's colour); pressed, the plate glows.
//   TUNER: drilled aluminium pedals, alloy paddles, carbon buttons with
//     anodised rims in the HUD's colour; pressed, the part sinks.

#include "input/touch_driving.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace play {

enum class TouchStyle { Juiced, Neon, Tuner };
// settings.toml's [touch] style: "juiced", "neon", "tuner".
std::optional<TouchStyle> touchStyleNamed(const std::string& name);
const char* touchStyleName(TouchStyle style);

// The HUD's colours (0..1): its panels' and its readouts'.
struct TouchColours {
    float panel[3] = {38 / 255.0f, 39 / 255.0f, 194 / 255.0f};
    float text[3] = {182 / 255.0f, 182 / 255.0f, 253 / 255.0f};
};

struct TouchLayer {
    // Its colour as drawn (the pixels' own multiplied by it).
    enum class Tint {
        Fixed,     // its own colours
        Body,      // the HUD panel's, lighter; pressed, lighter still
        Rim,       // the panel's half way to white; pressed, nearer
        Glow,      // the panel's near white
        Text,      // the HUD text's
        Dark,      // near black
        Cap,       // white; pressed, the panel's lit colour
        Accent,    // the HUD's colour at full strength
        Neon,      // the key's neon colour
        NeonCore,  // the same, whiter
        NeonRim,   // a faint white; pressed, the neon colour
        Meter,     // N2O left: a segment lit or dim
    };
    enum class When { Always, Up, Down };
    Tint tint = Tint::Fixed;
    When when = When::Always;
    float alpha = 1.0f;
    float rect[4] = {0, 0, 1, 1};  // left, top, right, bottom: fractions of the key's plate
    int meter = -1;                // Meter: its segment, from the empty end
    float burst = 0.0f;            // > 0: shown this many seconds after a press, fading
    int width = 0, height = 0;     // the picture's pixels
    std::vector<uint8_t> rgba;     // RGBA8, rows from the top
};

struct TouchLook {
    std::vector<TouchLayer> layers;
    float pressedScale = 1.0f;            // the plate's size while pressed
    bool label = false;                   // the key's label under its picture
    float labelX = 0.5f, labelY = 0.82f;  // the label's middle: fractions of the plate
    float labelSlant = 0.0f;              // its lean (pixels right a pixel up), as its panel's
};

constexpr int kTouchMeterSegments = 7;

// The plate a key's look fills, a fraction of its box: the pad's disc (a
// share of the smaller side, centred); a round key's disc (the smaller
// side); any other: the whole box.
float touchPlateShare(const input::TouchKey& key);

// `key`'s look in `style`, its plate `width` x `height` pixels.
TouchLook touchLook(TouchStyle style, const input::TouchKey& key, int width, int height);

// A layer's colour (RGBA, 0..1) as drawn: `pressed` the key, `held` how
// long (seconds); `nitro` the N2O left (0..1; below 0: no nitrous fitted).
void touchTint(TouchStyle style, const TouchLayer& layer, const input::TouchKey& key, bool pressed,
               const TouchColours& colours, float nitro, float out[4], float held = 0.0f);

} // namespace play
