// Tests for the particle effect definitions (assets::EffectDefs), the
// weather presets (game::parseWeatherPresets), the light flare keys
// (assets::parseLightFlare), surfaceeffects.txt and the skid marks
// (scene::SkidMarks): docs/formats/effects.md.

#include "assets/effects/effect_defs.h"
#include "assets/effects/light_flare.h"
#include "assets/effects/surface_effects.h"
#include "core/byte_reader.h"
#include "game/race/weather.h"
#include "scene/effects/skid_marks.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

bool near(float a, float b) {
    return std::fabs(a - b) < 1e-5f;
}

} // namespace

int main() {
    // surfaceeffects.txt: blocks in file order, kinds upper-cased.
    {
        const auto table = assets::parseSurfaceEffects(
            "[BeginSurfaceEffect] TARMAC_DRY\nSKID\t\tskid_tarmac\nTRACKS\t\ttracks_tarmac\n[EndSurfaceEffect]\n\n"
            "[BeginSurfaceEffect] SAND_DRY\ntracks tracks_sand\n[EndSurfaceEffect]\n");
        check(table.size() == 2 && table[0].name == "TARMAC_DRY" && table[0].effects.at("TRACKS") == "tracks_tarmac" &&
                  table[1].effects.at("TRACKS") == "tracks_sand",
              "surface effects: blocks and kinds");
    }

    // Skid marks: the rear axle slides while the car drives 1 m a frame.
    {
        assets::EffectDef tarmac;  // tracks_base's values
        tarmac.baseType = "TRACKS";
        tarmac.material = "track_tarmac";
        tarmac.points = 1000;
        tarmac.colourStart = {0, 0, 0, 180};
        tarmac.startSize = 0.08f;
        tarmac.lodOffMul = 36;
        assets::EffectDef sand = tarmac;  // tracks_sand: marks always
        sand.triggerLevel = 0;
        sand.minAmount = 1;
        sand.brightnessRange = 0;
        auto definitionFor = [&](int surface) { return surface == 1 ? &sand : &tarmac; };
        const float x[4] = {-80, 80, -80, 80}, z[4] = {130, 130, -130, -130};
        auto driver = [&](scene::SkidMarks& marks) {
            return [&marks, &x, &z](int from, int to, float slide, int surface = 0) {
                std::array<scene::SkidMarks::Wheel, 4> wheels;
                for (int f = from; f < to; ++f) {
                    const core::Vec3 car{0, 0, f * 100.0f};
                    for (size_t w = 0; w < 4; ++w) {
                        wheels[w].contact = true;
                        wheels[w].surface = surface;
                        wheels[w].point = car + core::Vec3{x[w], -30, z[w]};
                        wheels[w].slide = w >= 2 ? slide : 0.0f;
                    }
                    marks.update(wheels);
                }
            };
        };
        scene::SkidMarks marks(tarmac, definitionFor, 6, 1);
        auto drive = driver(marks);
        drive(0, 20, 1.0f);
        check(marks.strips(0) == 0 && marks.strips(1) == 0 && marks.strips(2) == 1 && marks.strips(3) == 1,
              "skid marks: a ribbon on each sliding wheel only");
        std::vector<scene::SkidRibbon> ribbons;
        marks.ribbons({0, 0, 1000}, ribbons);
        bool spacing = !ribbons.empty(), width = !ribbons.empty(), lift = !ribbons.empty();
        for (const scene::SkidRibbon& r : ribbons) {
            for (size_t j = 0; j < r.points.size(); ++j) {
                const core::Vec3 mid = (r.points[j].plus + r.points[j].minus) * 0.5f;
                const core::Vec3 half = (r.points[j].plus - r.points[j].minus) * 0.5f;
                const float w = std::sqrt(core::dot(half, half));
                width = width && w > 9.0f && w < 10.5f;  // START_SIZE x 117..127
                lift = lift && std::fabs(mid.y - (-30.0f + 10.0f)) < 1e-3f;
                if (j > 0 && j + 1 < r.points.size()) {  // the last one follows the wheel
                    const float dz = mid.z - (r.points[j - 1].plus.z + r.points[j - 1].minus.z) * 0.5f;
                    spacing = spacing && dz > 70.0f && dz < 140.0f;
                }
            }
        }
        check(ribbons.size() == 2 && ribbons[0].points.size() > 10, "skid marks: one ribbon per wheel");
        check(spacing, "skid marks: a point per frame at 1 m a frame (more than 70.7 cm)");
        check(width && lift, "skid marks: about 19.5 cm wide, 10 cm above the contact point");
        check(!ribbons.empty() && ribbons[0].points[0].alphaPlus == 0 && ribbons[0].points[1].alphaPlus > 100,
              "skid marks: fade in over the first point");
        const size_t before = ribbons[0].points.size();
        drive(20, 40, 0.0f);
        ribbons.clear();
        marks.ribbons({0, 0, 1000}, ribbons);
        check(marks.strips(2) == 1 && ribbons.size() == 2 && ribbons[0].points.size() <= before + 1,
              "skid marks: the mark ends when the wheel stops sliding");
        drive(40, 80, 1.0f);
        check(marks.strips(2) == 3, "skid marks: a new mark, split into ribbons of 26 points");
        ribbons.clear();
        marks.ribbons({0, 0, 6000}, ribbons);
        bool joined = ribbons.size() >= 4;
        for (size_t r = 1; r < ribbons.size(); ++r) {
            if (ribbons[r].points.size() < 2 || ribbons[r - 1].points.empty()) continue;
            const float gap = std::fabs(ribbons[r].points[0].plus.z - ribbons[r - 1].points.back().plus.z);
            if (gap > 0.01f && gap < 500.0f) joined = false;  // a split carries on from the same point
        }
        check(joined, "skid marks: a split ribbon carries on without a gap");

        // The car keeps NUM_POINTS / cars - 1 steps (165 a wheel here):
        // older marks go; ribbons beyond LOD_OFF_MUL (60 m) are not drawn.
        drive(80, 600, 1.0f);
        const size_t kept = marks.points();
        ribbons.clear();
        marks.ribbons({0, 0, 0}, ribbons);
        const bool startGone = ribbons.empty();
        ribbons.clear();
        marks.ribbons({0, 0, 50000}, ribbons);
        check(kept >= 2 * 165 && kept <= 2 * (165 + 8) && startGone && !ribbons.empty(),
              "skid marks: the last 165 steps kept, the older ones gone");
        ribbons.clear();
        marks.ribbons({0, 0, 59900 - 7000}, ribbons);
        float nearest = 1e30f;
        for (const scene::SkidRibbon& r : ribbons)
            for (const auto& p : r.points) nearest = std::min(nearest, std::fabs(p.plus.z - 52900.0f));
        check(!ribbons.empty() && nearest < 6200.0f, "skid marks: ribbons within 60 m of the eye");
    }
    // Ageing drops a ribbon whole once it is cut below 4 points.
    {
        assets::EffectDef tarmac;
        tarmac.baseType = "TRACKS";
        tarmac.points = 1000;
        tarmac.triggerLevel = 0.6f;
        scene::SkidMarks marks(tarmac, [&](int) { return &tarmac; }, 6, 1);
        std::array<scene::SkidMarks::Wheel, 4> wheels;
        bool noStubs = true, shortGone = false;
        std::vector<scene::SkidRibbon> ribbons;
        for (int f = 0; f < 400; ++f) {
            // Frames 0-5 a short mark (about 6 points), then a long one from frame 10.
            const bool sliding = f < 6 || f >= 10;
            for (size_t w = 0; w < 4; ++w) {
                wheels[w].contact = true;
                wheels[w].surface = 0;
                wheels[w].point = {float(w) * 100.0f, 0, f * 100.0f};
                wheels[w].slide = w >= 2 && sliding ? 1.0f : 0.0f;
            }
            marks.update(wheels);
            ribbons.clear();
            marks.ribbons({300, 0, 300}, ribbons);  // the eye at the short mark
            bool shortSeen = false;
            for (const scene::SkidRibbon& r : ribbons) {
                const float z = r.points.empty() ? 0.0f : r.points[0].plus.z;
                if (z < 700.0f) {
                    shortSeen = true;
                    if (f >= 7 && r.points.size() < 4) noStubs = false;  // once laid
                }
            }
            if (f > 20 && !shortSeen) shortGone = true;
        }
        check(noStubs, "skid marks: ageing never leaves a stub of 1-3 points");
        check(shortGone, "skid marks: the short mark ages away whole");
    }
    // A wheel keeps 240 / cars ribbons; sand marks without sliding.
    {
        assets::EffectDef tarmac;
        tarmac.baseType = "TRACKS";
        tarmac.points = 1000;
        assets::EffectDef sand = tarmac;
        sand.triggerLevel = 0;
        sand.minAmount = 1;
        scene::SkidMarks marks(tarmac, [&](int surface) { return surface == 1 ? &sand : &tarmac; }, 100, 1);
        std::array<scene::SkidMarks::Wheel, 4> wheels;
        for (int f = 0; f < 40; ++f) {
            for (size_t w = 0; w < 4; ++w) {
                wheels[w].contact = true;
                wheels[w].point = {float(w) * 100.0f, 0, f * 100.0f};
                wheels[w].slide = (f / 3) % 2 == 0 ? 1.0f : 0.0f;  // short marks, on and off
            }
            marks.update(wheels);
        }
        check(marks.strips(0) <= 2 && marks.strips(0) >= 1, "skid marks: 240 / cars ribbons a wheel at most");
        scene::SkidMarks onSand(tarmac, [&](int surface) { return surface == 1 ? &sand : &tarmac; }, 6, 1);
        for (int f = 0; f < 10; ++f) {
            for (size_t w = 0; w < 4; ++w) {
                wheels[w].contact = true;
                wheels[w].surface = 1;
                wheels[w].point = {float(w) * 100.0f, 0, f * 100.0f};
                wheels[w].slide = 0.0f;
            }
            onSand.update(wheels);
        }
        check(onSand.strips(0) == 1 && onSand.strips(1) == 1, "skid marks: sand marks without a slide");
    }

    // Light flares: the lamp file's keys, the defaults, the DRY variants.
    {
        const std::string lamp =
            "LIGHTFLARE = lamp_flare      \r\n"
            "LIGHTFLARE_SIZE = 2000\r\n"
            "LIGHTFLARE_FALLOFF_MIN = 90\r\n"
            "LIGHTFLARE_FALLOFF_MAX = 180\r\n"
            "LIGHTFLARE_YREFLECTION = lamp_reflect\r\n"
            "LIGHTFLARE_YREFLECT_SIZE_X = 450\r\n"
            "LIGHTFLARE_DRYYREFLECT_SIZE_X = 300\r\n";
        const auto wet = assets::parseLightFlare(lamp, true);
        check(wet && wet->texture == "lamp_flare", "flare: texture, trimmed");
        check(wet && near(wet->size, 2000) && near(wet->falloffMin, 90) && near(wet->falloffMax, 180),
              "flare: size and falloff");
        check(wet && near(wet->offset, 20) && near(wet->yReflectHeight, 200) && near(wet->yReflectAlphaTop, 128) &&
                  near(wet->yReflectAlphaBottom, 64) && near(wet->reflectionSize, 300),
              "flare: defaults");
        check(wet && near(wet->yReflectWidth, 450), "flare: wet race keeps the plain key");
        const auto dry = assets::parseLightFlare(lamp, false);
        check(dry && near(dry->yReflectWidth, 300) && dry->yReflection == "lamp_reflect",
              "flare: dry race takes the DRY key where there is one");
        check(!assets::parseLightFlare("TIME_OF_DAY = NIGHT\n", true), "flare: none without LIGHTFLARE");
    }

    // Detail scaling at [EndEffect] (detail 8), and SAME_AS copying the scaled
    // values, which its own [EndEffect] scales again (explode_sparks' size).
    {
        assets::EffectDefs defs(8.0f);
        defs.add(
            "[BeginEffect] chassis_sparks\nBASE_TYPE SPARKS\nNUM_POINTS 130\nSTART_SIZE 8\nGROWTH_RATE 0.03\n"
            "[EndEffect]\n"
            "[BeginEffect] explode_sparks\nSAME_AS chassis_sparks\nNUM_POINTS 50\nGROWTH_RATE 0.02\n[EndEffect]\n"
            "[BeginEffect] skid_base\nBASE_TYPE SMOKE\nNUM_POINTS 30\nGROWTH_RATE 150\n[EndEffect]\n"
            "[BeginEffect] skid_Tarmac\nSAME_AS skid_base\n[EndEffect]\n"
            "[BeginEffect] Leaves\nBASE_TYPE LEAVES\nNUM_POINTS 150\n[EndEffect]\n"
            "[BeginEffect] big\nBASE_TYPE SPARKS\nNUM_POINTS 2000\n[EndEffect]\n");
        const assets::EffectDef* s = defs.find("chassis_sparks");
        const assets::EffectDef* e = defs.find("explode_sparks");
        check(s && s->points == 520 && std::fabs(s->startSize - 8.0f / 1.7f) < 1e-4f &&
                  std::fabs(s->growthRate - 0.03f / 1.35f) < 1e-6f,
              "detail: SPARKS points x 4, size / 1.7, length / 1.35");
        check(e && e->points == 200 && std::fabs(e->startSize - 8.0f / 1.7f / 1.7f) < 1e-4f,
              "detail: SAME_AS scales the copied size again");
        const assets::EffectDef* t = defs.find("skid_tarmac");
        check(t && t->points == 120 && std::fabs(t->growthRate - 150.0f / 4.0f) < 1e-3f,
              "detail: SMOKE copied by SAME_AS scaled twice (x 2 x 2)");
        check(defs.find("leaves") && defs.find("leaves")->points == 2400, "detail: LEAVES points x 16");
        check(defs.find("big") && defs.find("big")->points == 3000, "detail: points capped at 3000");
        assets::EffectDefs raw;
        raw.add("[BeginEffect] a\nBASE_TYPE SPARKS\nNUM_POINTS 130\n[EndEffect]\n");
        check(raw.find("a") && raw.find("a")->points == 130, "detail 0: the files' numbers");
    }

    // Definitions: defaults, SAME_AS, comments, commas, later files replacing.
    {
        assets::EffectDefs defs;
        defs.add(
            ";; a comment\n"
            "[BeginEffect]\tskid_base\n"
            "BASE_TYPE\tSMOKE\n"
            "COLOUR_START\t0, 0, 0, 180 ;; black\n"
            "NUM_POINTS\t40\n"
            "SOUND_EFFECT skid_road_dry\n"
            "SOUND_PITCHMUL 20.0f\n"
            "[EndEffect]\n"
            "[BeginEffect] skid_sand\n"
            "SAME_AS skid_base\n"
            "NUM_POINTS 30\n"
            "MY_MOD_KEY 7 8\n"
            "[EndEffect]\n",
            "test");
        const assets::EffectDef* base = defs.find("SKID_BASE");
        const assets::EffectDef* sand = defs.find("skid_sand");
        check(base && base->points == 40 && near(base->colourStart[3], 180) && near(base->colourStart[0], 0) &&
                  near(base->soundPitchMul, 20) && base->sounds.size() == 1,
              "definitions: values, commas, '20.0f', comments, case-insensitive names");
        check(base && base->material == "smoke_tarmac" && near(base->emitInterval, 0.1f) &&
                  near(base->triggerLevel, 0.6f) && near(base->lodOffMul, 1.0e6f),
              "definitions: the [BeginEffect] defaults (EffectDefs::ParseBeginEffect)");
        check(sand && sand->name == "skid_sand" && sand->points == 30 && near(sand->colourStart[3], 180) &&
                  sand->sounds.size() == 1 && near(sand->number("MY_MOD_KEY", 1), 8),
              "definitions: SAME_AS copies all but the name; unknown keys kept");
        defs.add("[BeginEffect] skid_base\nNUM_POINTS 5\n[EndEffect]\n", "mod");
        check(defs.find("skid_base")->points == 5 && defs.find("skid_base")->sounds.empty() && defs.size() == 2,
              "definitions: a later file's definition replaces the earlier one");
    }

    // Weather presets.
    {
        const auto presets = game::parseWeatherPresets(
            "# comment\n[Clear]\natmosphere = \"dry\"\neffects = \"dry\"\n"
            "camera-effects = [\"a\", \"b\"]\n\n[Storm]\natmosphere = \"storm\"\n"
            "effects = \"wet\"\ncamera-effects = \"rain1\"\nambient = \"rain\"\n"
            "wet = true\n");
        const auto storm = presets.find("storm");
        check(presets.size() == 2 && storm != presets.end() && storm->second.name == "Storm" &&
                  storm->second.atmosphere == "storm" && storm->second.wet && storm->second.ambient == "rain" &&
                  presets.at("clear").cameraEffects.size() == 2 && !presets.at("clear").wet,
              "weather presets: names, keys and effect lists");
        bool threw = false;
        try {
            game::parseWeatherPresets("[Clear]\nfog = \"thick\"\n");
        } catch (const core::ParseError&) {
            threw = true;
        }
        check(threw, "weather presets: an unknown key is an error");
        threw = false;
        try {
            game::parseWeatherPresets("[Clear]\nwet = \"yes\"\n");
        } catch (const core::ParseError& e) {
            threw = std::string(e.what()).find("line 2") != std::string::npos;
        }
        check(threw, "weather presets: a value of the wrong type is an error at its line");
    }

    std::printf("%s (%d failure(s))\n", failures ? "FAILED" : "passed", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
