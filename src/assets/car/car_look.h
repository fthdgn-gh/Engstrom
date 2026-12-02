#pragma once

// How one car is dressed: the visual half of the game's car record: its body parts, rims, exhaust, paint, decal, neon,
// window tint and ride height (docs/formats/car-defs.md, "Visual parts").
// Plain data: game::dressArcadeCars fills it, scene::CarModel draws it.

#include "assets/car/car_defs.h"

#include <array>
#include <string>

namespace assets {

struct CarLook {
    // The visual slots (FBUMP RBUMP BONNET SPOILER SKIRT HEADLIGHTS
    // REARLIGHTS WMIRROR DECAL): an index into the car's PartList for the
    // slot, kStock for the STANDARD part (if the car has a real one), kNone
    // for nothing.
    static constexpr int kStock = -1, kNone = 0x7f;
    std::array<int, kVisualSlots> slots{kStock, kStock, kStock, kStock, kStock, kStock, kStock, kStock, kStock};

    // Rims and exhaust: a SHAPE from wheels.txt / exhausts.txt, or "" for
    // the car's STANDARDWHEELS / STANDARDEXHAUST.
    std::string rim, exhaust;
    // The rims' colour (applied when set; custom rims only).
    bool rimColoured = false;
    float rimColour[3] = {0.5f, 0.5f, 0.5f};

    // Paint, pushed into the <id>_BODY material. The record's
    // defaults are a grey (8b8b8b, c3c3c3, 8b8b8b, 0.5, 0.1).
    Paint paint = defaultPaint();
    float decalColour[3] = {0.5f, 0.5f, 0.5f};  // a Coloured Spec ABlend vinyl's tint
    bool neon = false;                          // slot 9 fitted
    float neonColour[3] = {1, 0, 0};
    float tint = 0;  // the glass's base opacity toward black
    // The race HUD's colours (its panels and text; a career car's record):
    // used when set (race-hud.md, "HUD colours").
    bool dials = false;
    float dialPanel[3] = {0, 0, 0}, dialText[3] = {1, 1, 1};
    // The sponsor stickers (docs/formats/car-defs.md, "Sponsor stickers"):
    // the maker of each performance part fitted (categories 0..8, "" none)
    // on its sticker, in this colour; all "" with the stickers off.
    std::array<std::string, 9> stickers{};
    float stickerColour[3] = {1, 1, 1};
    float rideHeight = 0;  // the body drops MAXDROPHEIGHT x this, cm

    static Paint defaultPaint() {
        Paint p;
        p.name = "record default";
        for (int i = 0; i < 3; ++i) {
            p.base[i] = p.pearlescent[i] = 0x8b / 255.0f;
            p.metallic[i] = 0xc3 / 255.0f;
        }
        p.metallicShine = 0.5f;
        p.pearlescentShine = 0.1f;
        return p;
    }
};

} // namespace assets
