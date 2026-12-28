#include "game/race/car_looks.h"

#include "core/config_file.h"
#include "core/game_files.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>

namespace game {

namespace {

using assets::CarLook;
using assets::PartCategory;

void rgb(const std::array<float, 3>& c, float out[3]) {
    for (int i = 0; i < 3; ++i) out[i] = c[size_t(i)] / 255.0f;
}

// A colour given as 1, 1, x in the race file means "none".
bool unset(const float c[3]) {
    return std::abs(c[0] * 255.0f - 1.0f) < 0.01f && std::abs(c[1] * 255.0f - 1.0f) < 0.01f;
}

std::string shape(const assets::PartCatalogue& catalogue, PartCategory category, int index) {
    const assets::PerformancePart* p = index >= 0 ? catalogue.find(category, index) : nullptr;
    return p ? p->shape : std::string();
}

// The game's part randomiser, its visual half: `best` is the
// prototype level (mod level 4).
void randomise(CarLook& look, const assets::CarDef& def, bool best, const LookTables& tables,
               std::minstd_rand& random) {
    for (int slot = 0; slot < 8; ++slot) {
        const int n = int(assets::partList(def, slot).meshes.size());
        if (n == 1) look.slots[size_t(slot)] = 0;
        if (n > 1) look.slots[size_t(slot)] = 1 + int(random() % uint32_t(n - 1));  // never the stock part
    }
    // The vinyl: the prototype's PROTO decal, else any but PROTO and the
    // last eight (the crews' and FANDF_VS10).
    const int decals = int(assets::partList(def, 8).meshes.size());
    if (best) {
        if (decals > 0) look.slots[8] = 0;
    } else if (decals > 9) {
        look.slots[8] = 1 + int(random() % uint32_t(decals - 1 - 8));
    }
    look.neon = true;
    if (!tables.neon.empty()) rgb(tables.neon[random() % tables.neon.size()], look.neonColour);
    if (!tables.decal.empty()) rgb(tables.decal[random() % tables.decal.size()], look.decalColour);
    look.tint = best ? 0.8f : 0.5f;
    look.rideHeight = best ? 1.0f : 0.8f;
}

// A rival in its crew's colours, as the career dresses them
// (docs/formats/career.md, "A rival crew's look"; game::career::applyCrewLook
// is the same on a career car's record). `prototype`: it keeps its PROTO vinyl.
void dressInCrew(CarLook& look, size_t crew, const assets::CarDef& def, bool prototype,
                 const assets::PartCatalogue& catalogue, const LookTables& tables) {
    const assets::CrewFile& f = tables.crews[crew];
    const auto paint = [](const assets::CrewFile::Rgb& c, float out[3]) {
        rgb({float(c.r), float(c.g), float(c.b)}, out);
    };
    paint(f.base, look.paint.base);
    paint(f.metallic, look.paint.metallic);
    paint(f.pearl, look.paint.pearlescent);
    look.paint.metallicShine = f.metallicShine;
    look.paint.pearlescentShine = f.pearlShine;
    if (const std::string rim = shape(catalogue, PartCategory::Wheel, f.wheels); !rim.empty()) look.rim = rim;
    if (f.wheelColour >= 0 && size_t(f.wheelColour) < tables.wheel.size()) {
        look.rimColoured = true;
        rgb(tables.wheel[size_t(f.wheelColour)], look.rimColour);
    }
    look.neon = !tables.neon.empty();
    if (look.neon)
        rgb(tables.neon[f.neon >= 0 && size_t(f.neon) < tables.neon.size() ? size_t(f.neon) : 0], look.neonColour);
    const int vinyl = int(assets::partList(def, 8).meshes.size()) - tables.crewVinyls[crew];
    if (!prototype && vinyl >= 0) look.slots[8] = vinyl;
    std::fill(look.decalColour, look.decalColour + 3, 0.0f);
}

} // namespace

void fitStickers(CarLook& look, const std::array<int, assets::kPartCategories>& slots,
                 const assets::PartCatalogue& catalogue) {
    for (size_t k = 0; k < look.stickers.size(); ++k) {
        const assets::PerformancePart* p = slots[k] < 0 ? nullptr : catalogue.find(PartCategory(k), slots[k]);
        look.stickers[k] = p ? p->supplier : std::string();
    }
}

LookTables loadLookTables(const std::string& installDir) {
    core::GameFiles files(installDir);
    files.mount("scripts.dat");
    LookTables t;
    if (auto text = assets::readCarDefsText(files)) {
        t.neon = assets::parseNeonColours(*text);
        t.decal = assets::parseColourList(*text, "[decalColour]");
        t.wheel = assets::parseColourList(*text, "[WheelColour]");
    }
    if (auto text = files.read("cmscrews.txt")) t.crews = assets::parseCareerCrews({text->begin(), text->end()});
    for (const core::GameFiles::ConfigText& layer : core::GameFiles::readConfigLayers("career.toml")) {
        const toml::table config = core::parseConfig(layer.text, layer.source);
        const toml::array* vinyls = config["crew-vinyls"].as_array();
        for (size_t i = 0; vinyls && i < t.crewVinyls.size() && i < vinyls->size(); ++i)
            t.crewVinyls[i] = (*vinyls)[i].value_or(0);
    }
    return t;
}

std::vector<CarLook> arcadeLooks(const RaceSpec& race, const std::vector<RaceEntry>& entries,
                                 const assets::CarDefs& defs, const assets::PartCatalogue& catalogue,
                                 const LookTables& tables) {
    // The race's place in the file as the game indexes it: entry raceA x 5 +
    // raceB (GUESS: arcade race n is entry n - 1).
    const int raceA = (race.number - 1) / 5, raceB = (race.number - 1) % 5;
    // The draws: a generator of their own, after the parts' (the game's
    // rand() sequence is not reproduced).
    std::minstd_rand random(uint32_t(race.number) * 2246822519u + 7u + race.seed * 40503u);
    std::vector<CarLook> looks;
    int opponent = 0;
    for (const RaceEntry& e : entries) {
        CarLook look;
        const assets::CarDef* def = defs.find(e.car);
        if (!def) {
            looks.push_back(look);
            continue;
        }
        // Mod level 1..4 dresses the car.
        const RaceSpecCar* line = nullptr;
        for (const RaceSpecCar& c : race.cars) {
            if (c.driver == e.driver && c.member == e.member && c.car == e.car) line = &c;
        }
        const int level = line ? line->modLevel : 0;
        if (race.crewLooks && line) random.seed(driverSeed(*line) + 7u);
        // (A custom race's parts level dresses the car too.)
        if (level > 0 || (line && line->partsLevel >= 0)) randomise(look, *def, level >= 4, tables, random);
        // Rims and exhaust: the fitted parts' (wheels.txt, exhausts.txt SHAPE).
        look.rim = shape(catalogue, PartCategory::Wheel, e.parts.slot[size_t(PartCategory::Wheel)]);
        look.exhaust = shape(catalogue, PartCategory::Exhaust, e.parts.slot[size_t(PartCategory::Exhaust)]);
        // The sponsor stickers: on (the car record's default), white.
        fitStickers(look, e.parts.slot, catalogue);

        // A custom race's colour (the palette's).
        const bool ownPaint = line && line->paint >= 0 && size_t(line->paint) < defs.paints.size();
        if (ownPaint) look.paint = defs.paints[size_t(line->paint)];
        if (!ownPaint && line && line->hasColour) look.paint = line->colour;
        if (line && line->dialColour >= 0 && size_t(line->dialColour) < defs.dialColours.size()) {
            const assets::DialColour& dial = defs.dialColours[size_t(line->dialColour)];
            look.dials = true;
            std::copy(dial.panel, dial.panel + 3, look.dialPanel);
            std::copy(dial.text, dial.text + 3, look.dialText);
        }
        if (e.player && !race.custom) {
            // The race's livery and a bonnet by its number.
            if (race.hasPaint) look.paint = race.paint;
            if (race.decal >= 0) {
                look.slots[8] = race.decal;
                std::copy(race.decalColour, race.decalColour + 3, look.decalColour);
            }
            const std::string rim = shape(catalogue, PartCategory::Wheel, race.wheel);
            if (!rim.empty()) look.rim = rim;
            if (!unset(race.wheelColour)) {
                look.rimColoured = true;
                std::copy(race.wheelColour, race.wheelColour + 3, look.rimColour);
            }
            look.neon = !unset(race.neonColour);
            if (look.neon) std::copy(race.neonColour, race.neonColour + 3, look.neonColour);
            const int bonnets = int(assets::partList(*def, 2).meshes.size());
            if (bonnets > 0 && !race.crewLooks) look.slots[2] = ((raceA + 1) * (raceB + 1)) % bonnets;
        } else if (!ownPaint && !(line && line->hasColour) && !defs.paints.empty()) {
            // A palette colour by the race and the car (GUESS:
            // the counter is the opponent's place in the race's list). Kept
            // within the palette for any race number (a custom race's is 0).
            const int i = opponent++;
            const int n = int(defs.paints.size());
            int entry = ((raceA + i) * 5 + raceB) % 30;
            if (entry < 0) entry += 30;
            look.paint = defs.paints[size_t(entry % n)];
        }
        if (race.crewLooks && !e.player && e.driver > 0 && size_t(e.driver) < tables.crews.size())
            dressInCrew(look, size_t(e.driver), *def, level >= 4, catalogue, tables);
        looks.push_back(look);
    }
    return looks;
}

void markBodyKit(std::vector<RaceEntry>& entries, const std::vector<assets::CarLook>& looks) {
    constexpr size_t kFrontBumper = 0, kSpoiler = 3;
    for (size_t i = 0; i < entries.size() && i < looks.size(); ++i) {
        entries[i].parts.customSpoiler = looks[i].slots[kSpoiler] > 0;
        entries[i].parts.customFrontBumper = looks[i].slots[kFrontBumper] > 0;
    }
}

} // namespace game
