// Tests for the port's own config files (core/config_file.h): the files in
// config/ parse with their readers, and errors name the file and the line.

#include "assets/frontend/high_scores.h"
#include "assets/frontend/languages.h"
#include "assets/track/intro_camera.h"
#include "core/byte_reader.h"
#include "core/config_file.h"
#include "game/race/weather.h"
#include "input/controls.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <tuple>
#include <sstream>
#include <string>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

std::string readConfig(const std::string& name) {
    std::ifstream in(std::string(ENGSTROM_CONFIG_DIR) + "/" + name);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

// Runs `parse`, printing the error of a file that does not parse.
template <typename Parse>
bool parses(Parse parse) {
    try {
        parse();
        return true;
    } catch (const core::ParseError& e) {
        std::printf("  %s\n", e.what());
        return false;
    }
}

} // namespace

int main() {
    // Errors: the file and the line.
    std::string error;
    try {
        core::parseConfig("a = 1\nb = \n", "test.toml");
    } catch (const core::ParseError& e) {
        error = e.what();
    }
    check(error.rfind("test.toml line 2: ", 0) == 0, "a syntax error names the file and its line");
    const toml::table values = core::parseConfig("list = [1, \"b\", true, 0.5]\none = \"x\"\n", "t");
    check(core::configList(*values.get("list")) == std::vector<std::string>{"1", "b", "true", "0.5"},
          "an array's values as text");
    check(core::configList(*values.get("one")) == std::vector<std::string>{"x"}, "a single value is a list of one");

    // The port's files.
    check(parses([] {
              const auto routes = assets::parseRouteList(readConfig("record-routes.toml"));
              if (routes.size() != 109 || routes[1] != "Angel_North_R1" || routes[108] != "Speedway_P2P_rev")
                  throw core::ParseError("record-routes.toml: not the 108 routes");
          }),
          "config/record-routes.toml: 108 routes by slot");
    check(parses([] {
              const auto districts = assets::parseByTrack(readConfig("districts.toml"), "districts.toml");
              if (districts.size() != 9 || districts.at("engstrom district") != "San Ricardo")
                  throw core::ParseError("districts.toml: not the 9 tracks");
          }),
          "config/districts.toml: 9 tracks");
    check(parses([] {
              const auto effects = assets::parseByTrack(readConfig("scattered-effects.toml"), "scattered-effects.toml");
              if (effects.size() != 9 || effects.at("campbell hills") != "Leaves")
                  throw core::ParseError("scattered-effects.toml: not the 9 tracks");
          }),
          "config/scattered-effects.toml: 9 tracks");
    check(parses([] {
              const auto presets = game::parseWeatherPresets(readConfig("weather.toml"));
              const auto& wet = presets.at("wet");
              if (presets.size() != 2 || !wet.wet || wet.cameraEffects.size() != 3 || wet.ambient != "rain" ||
                  presets.at("clear").wet)
                  throw core::ParseError("weather.toml: not Clear and Wet");
          }),
          "config/weather.toml: Clear and Wet");

    {
        // The languages: eight, each with its own letter and caption extension.
        const auto languages = assets::parseLanguages(readConfig("languages.toml"), "languages.toml");
        std::string letters;
        for (const auto& l : languages) letters += l.letter;
        check(languages.size() == 8 && letters == "efgiscpr" && languages[0].extension == "eng" &&
                  assets::findLanguage(languages, 9).id == "english" &&
                  assets::findLanguage(languages, "German").text == "german.txt",
              "config/languages.toml: the game's eight, by letter");
    }

    {
        // The MODERN controls preset: every control known, and no key drives
        // two actions.
        std::vector<std::string> unknown;
        const auto maps =
            input::parseControlsToml(readConfig("controls-modern.toml"), "controls-modern.toml", &unknown);
        std::map<int, std::string> keys;
        bool clash = false;
        for (const input::ActionMap& m : maps) {
            for (const input::Binding& b : m.bindings) {
                for (const input::Control& c : {b.control, b.control2}) {
                    if (c.kind != input::Control::Kind::Key) continue;
                    auto [it, added] = keys.emplace(c.index, b.action);
                    clash = clash || (!added && it->second != b.action);
                }
            }
        }
        check(maps.size() == 1 && maps[0].name == "DRIVER1" && unknown.empty() && !clash && keys.size() > 20,
              "config/controls-modern.toml: DRIVER1, every control known, no key twice");
        const toml::table controls = core::parseConfig(readConfig("controls.toml"), "controls.toml");
        check(controls["presets"].as_array() && controls["presets"].as_array()->size() == 6 &&
                  controls["rows"].as_array() && controls["rows"].as_array()->size() == 13,
              "config/controls.toml: six presets (two the Vita's, one the PS5's), thirteen rows");
        // The consoles' presets: pad only, every control known.
        for (const char* file : {"controls-vita.toml", "controls-vita-face.toml", "controls-playstation.toml"}) {
            std::vector<std::string> vitaUnknown;
            const auto vitaMaps = input::parseControlsToml(readConfig(file), file, &vitaUnknown);
            check(vitaMaps.size() == 1 && vitaMaps[0].name == "DRIVER1" && vitaUnknown.empty() &&
                      vitaMaps[0].bindings.size() >= 16,
                  (std::string("config/") + file + ": DRIVER1, every control known").c_str());
        }
        // The PS5's: no button or stick direction drives two actions (the
        // game's pad file had the third crew order row on the handbrake and
        // reverse buttons).
        {
            const auto ps = input::parseControlsToml(readConfig("controls-playstation.toml"),
                                                     "controls-playstation.toml", nullptr);
            std::map<std::tuple<int, int, int>, std::string> used;
            bool clash = false;
            for (const input::Binding& b : ps.at(0).bindings) {
                const auto key = std::make_tuple(int(b.control.kind), b.control.index, b.sign);
                auto [it, added] = used.emplace(key, b.action);
                clash = clash || (!added && it->second != b.action);
                // A whole axis clashes with either of its halves.
                for (int half : {-1, 1}) {
                    if (b.sign != 0) break;
                    auto h = used.find(std::make_tuple(int(b.control.kind), b.control.index, half));
                    clash = clash || (h != used.end() && h->second != b.action);
                }
                if (b.sign != 0) {
                    auto whole = used.find(std::make_tuple(int(b.control.kind), b.control.index, 0));
                    clash = clash || (whole != used.end() && whole->second != b.action);
                }
            }
            check(!clash, "config/controls-playstation.toml: no control drives two actions");
        }
    }

    {
        // Engstrom's own words: every language of languages.toml has every
        // English text.
        const toml::table strings = core::parseConfig(readConfig("strings.toml"), "strings.toml");
        const toml::table* english = strings["english"].as_table();
        bool complete = english && !english->empty();
        for (const assets::Language& l : assets::parseLanguages(readConfig("languages.toml"), "languages.toml")) {
            const toml::table* own = strings[l.id].as_table();
            complete = complete && own;
            if (!own || !english) continue;
            for (const auto& [key, value] : *english) complete = complete && own->contains(key.str());
        }
        check(complete, "config/strings.toml: every language has every English text");
    }

    std::printf("%s (%d failure(s))\n", failures ? "FAILED" : "passed", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
