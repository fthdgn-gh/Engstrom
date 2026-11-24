#pragma once

// A node's light flare settings: the LIGHTFLARE_* keys in the text of a
// track .dlh node or a car .boh node, with the game's defaults for unset
// keys. Format and drawing:
// docs/formats/effects.md "Light flares".

#include <map>
#include <optional>
#include <string>

namespace assets {

struct LightFlareDesc {
    std::string texture;      // LIGHTFLARE: the flare
    std::string reflection;   // LIGHTFLARE_REFLECTION: drawn in the cars' environment map
    std::string yReflection;  // LIGHTFLARE_YREFLECTION: the streak on a wet road
    float size = 100;         // LIGHTFLARE_SIZE (cm): the flare's width far away
    // LIGHTFLARE_FALLOFF_MIN/MAX (degrees from the beam, the node's -Y):
    // full within MIN, gone at MAX.
    float falloffMin = 2, falloffMax = 8;
    float offset = 20;           // LIGHTFLARE_OFFSET (cm): the occlusion test point along the beam
    float reflectionSize = 300;  // LIGHTFLARE_REFLECTION_SIZE
    float yReflectWidth = 100;   // LIGHTFLARE_YREFLECT_SIZE_X (cm)
    float yReflectHeight = 200;  // LIGHTFLARE_YREFLECT_SIZE_Y (cm)
    float yReflectAlphaTop = 128, yReflectAlphaBottom = 64;  // LIGHTFLARE_YREFLECT_ALPHA_TOP/BOTTOM, 0-255
    // LIGHTFLARE_BRIGHTNESS is read but never used by the game.
};

// The flare a node's "KEY = value" text describes, or nothing without a
// LIGHTFLARE key. In a dry race a LIGHTFLARE_DRY* key (DRYYREFLECTION,
// DRYYREFLECT_SIZE_X...) replaces its plain one; no shipped file has one.
std::optional<LightFlareDesc> parseLightFlare(const std::string& properties, bool wet);
// The same from keys already split (a .boh light node's, assets::BohNode).
std::optional<LightFlareDesc> parseLightFlare(const std::map<std::string, std::string>& keys, bool wet);

} // namespace assets
