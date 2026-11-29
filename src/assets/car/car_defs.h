#pragma once

// Car definitions and the paint palette from scripts.dat\cardefs.txt.
// Format: docs/formats/car-defs.md

#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace assets {

struct CarPart {
    std::string slot;   // FBUMP, RBUMP, BONNET, SPOILER, SKIRT, DECAL, WMIR_L, WMIR_R
    std::string mesh;   // e.g. "350Z_SPOILER_VS4"
    std::string brand;  // e.g. "NUUK"; may be empty
};

struct CarDef {
    std::string id;           // as in cars/<id>.dat, e.g. "350Z"
    std::string displayName;  // e.g. "350Z", "2004 FOCUS ZTS"
    std::string manufacturer;
    std::string country;
    int value = 0;
    bool soldUsed = false;                             // STATE: any word but NEW (the career's dealer sells it used)
    std::map<std::string, std::string> standardParts;  // slot -> mesh
    std::string standardWheels;                        // mesh, e.g. "WHEEL_350Z"
    std::string standardExhaust;                       // mesh, e.g. "EXHAUST_S16"
    std::vector<CarPart> customParts;
    std::set<std::string> allowNone;  // slots that may be left empty
    std::string engineSound;
    bool stockTurbo = false;     // STOCKTURBO: a turbo as standard
    float maxDropHeight = 6.0f;  // MAXDROPHEIGHT: the body's drop at full ride height, cm
};

// A visual slot's choices as the game lists them: the STANDARD
// mesh first if the car has one, then the CUSTOM ones in file order. A car
// record's slot byte indexes this list (docs/formats/car-defs.md, "Visual
// parts"). Slots: FBUMP RBUMP BONNET SPOILER SKIRT HEADLIGHTS REARLIGHTS
// WMIRROR DECAL (0..8).
struct PartList {
    std::vector<std::string> meshes;
    bool firstIsStandard = false;  // entry 0 is a real STANDARD (not "NONE")
    bool allowNone = false;        // ALLOW_NONE
};
constexpr int kVisualSlots = 9;
extern const char* const kVisualSlotNames[kVisualSlots];
PartList partList(const CarDef& car, int slot);

struct Paint {
    std::string name;    // from the comment above the block, e.g. "snow white"
    float base[3] = {};  // 0-1
    float metallic[3] = {};
    float metallicShine = 0;  // 0-1
    float pearlescent[3] = {};
    float pearlescentShine = 0;  // 0-1
};

// A HUD colour the garage offers ([DialColour] lines, read in pairs by
//): the race HUD's panels, rev counter and map frame take the
// first, their digital readouts the second.
struct DialColour {
    float panel[3] = {};  // 0-1
    float text[3] = {};
};

struct CarDefs {
    std::vector<CarDef> cars;
    std::vector<Paint> paints;            // the [BeginColour] palette
    std::vector<DialColour> dialColours;  // in file order (11 in 1.1)

    // Case-insensitive lookup by id; nullptr if absent.
    const CarDef* find(const std::string& id) const;
};

CarDefs parseCarDefs(const std::vector<uint8_t>& data);

// arcadecollection.txt: each car's own colour, the one custom race's car
// screen first shows (docs/formats/car-defs.md, "Default colours"), by
// lower-case car id. BaseColour is the base and the pearlescent colour,
// MetallicColour the metallic one; the shines are the game's defaults
// (metallic 0.5, pearlescent 0.1).
std::map<std::string, Paint> parseCarCollection(const std::vector<uint8_t>& data);
// The same in file order, each car's id as written: a career's first garage
// (cmsplayerscrewcollection.txt; docs/formats/career.md).
std::vector<std::pair<std::string, Paint>> parseCarCollectionList(const std::vector<uint8_t>& data);

// The neon underglow colours (cardefs.txt "[NeonColour] r g b" lines, RGB
// 0..255), from which the game picks one at random for each car whose parts
// it randomises.
std::vector<std::array<float, 3>> parseNeonColours(const std::vector<uint8_t>& data);
// Any such list by its key: "[decalColour]", "[WheelColour]" (the garage's
// and the randomiser's choices, RGB 0..255).
std::vector<std::array<float, 3>> parseColourList(const std::vector<uint8_t>& data, const std::string& key);

} // namespace assets
