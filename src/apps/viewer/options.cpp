#include "options.h"

#include "core/text.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

namespace viewer {

namespace {

// Modes as bits, for the options' "where" masks.
constexpr unsigned bit(Mode m) {
    return 1u << unsigned(m);
}
constexpr unsigned kCar = bit(Mode::Car), kTrack = bit(Mode::Track), kDrive = bit(Mode::Drive), kRace = bit(Mode::Race),
                   kReplay = bit(Mode::Replay), kUi = bit(Mode::Ui);
constexpr unsigned kDriving = kDrive | kRace | kReplay;
constexpr unsigned kAll = kCar | kTrack | kDriving | kUi;

struct ModeInfo {
    Mode mode;
    const char* name;
    const char* arguments;
    const char* summary;
};

const ModeInfo kModes[] = {
    {Mode::Car, "car", "[name]", "a car alone (Left/Right: the next car, P: the next paint)"},
    {Mode::Track, "track", "<name>", "a track, e.g. \"Campbell Hills\" (Left/Right: the next route)"},
    {Mode::Drive, "drive", "<car> <track>", "drive a car on a track, no race"},
    {Mode::Race, "race", "<n>", "arcade race n (arcaderaces.txt), as the game runs it"},
    {Mode::Replay, "replay", "<file.jrp>", "a recorded race again; quits when it ends"},
    {Mode::Ui, "ui", "<window>", "a UI window of ui.dat (e.g. hud_race) over a car, or a track with --track"},
};

const char* const kGroups[] = {"Game", "Scene", "Display", "Camera", "Capture", "Driving and races", "Replay"};

struct OptionSpec {
    const char* name;
    const char* argument;  // nullptr: a flag
    int group;             // index into kGroups
    unsigned modes;
    const char* help;
    // Applies the value (empty for flags); returns an error message or "".
    std::function<std::string(Options&, const std::string&)> apply;
};

std::string toFloat(const std::string& v, float& out) {
    char* end = nullptr;
    out = std::strtof(v.c_str(), &end);
    return end == v.c_str() || *end ? "not a number: " + v : "";
}

std::string toInt(const std::string& v, int& out) {
    char* end = nullptr;
    out = int(std::strtol(v.c_str(), &end, 10));
    return end == v.c_str() || *end ? "not a whole number: " + v : "";
}

std::string text(std::string& out, const std::string& v) {
    out = v;
    return "";
}

const std::vector<OptionSpec>& specs() {
    static const std::vector<OptionSpec> list = {
        // Game
        {"--game", "DIR", 0, kAll, "the Juiced install (remembered for the next runs)",
         [](Options& o, const std::string& v) { return text(o.gameDir, v); }},
        {"--mods", "DIR", 0, kAll, "the mods folder (default: mods/ next to the viewer)",
         [](Options& o, const std::string& v) { return text(o.modsDir, v); }},
        {"--no-mods", nullptr, 0, kAll, "the game as it is",
         [](Options& o, const std::string&) {
             o.mods = false;
             return std::string();
         }},
        // Scene
        {"--car", "NAME", 1, kTrack | kUi, "a car (on the track: on its pole position)",
         [](Options& o, const std::string& v) { return text(o.car, core::toLower(v)); }},
        {"--track", "NAME", 1, kUi, "a track behind the window",
         [](Options& o, const std::string& v) { return text(o.track, v); }},
        {"--route", "N", 1, kTrack | kDrive | kUi, "the track's route (default 0)",
         [](Options& o, const std::string& v) { return toInt(v, o.route); }},
        {"--free-roam", nullptr, 1, kTrack | kDrive, "the whole district: all the track's routes at once",
         [](Options& o, const std::string&) {
             o.freeRoam = true;
             return std::string();
         }},
        {"--time", "T", 1, kTrack | kDrive | kUi, "morn, noon (default), eve or night",
         [](Options& o, const std::string& v) {
             o.timeOfDay = core::toLower(v);
             const std::string& t = o.timeOfDay;
             return t == "morn" || t == "noon" || t == "eve" || t == "night" ? std::string()
                                                                              : "unknown time of day: " + v;
         }},
        {"--weather", "NAME", 1, kTrack | kDrive | kRace | kUi,
         "a preset of config/weather.toml (Clear, Wet...; default: the race's, else Clear)",
         [](Options& o, const std::string& v) { return text(o.weather, v); }},
        {"--paint", "N", 1, kCar | kTrack | kDrive | kUi, "a paint of cardefs.txt (-1: the car's own)",
         [](Options& o, const std::string& v) { return toInt(v, o.paint); }},
        // Display
        {"--window", "WxH", 2, kAll, "the window's size (default 1280x720)",
         [](Options& o, const std::string& v) {
             const size_t x = v.find_first_of("xX");
             if (x == std::string::npos) return "not a size: " + v;
             o.windowWidth = std::max(320, std::atoi(v.c_str()));
             o.windowHeight = std::max(240, std::atoi(v.c_str() + x + 1));
             return std::string();
         }},
        {"--reflection", "N", 2, kAll,
         "the game's REFLECTION option: 0 still, 1-2 half the cube a frame (default 2), 3 all of it",
         [](Options& o, const std::string& v) {
             o.reflection = std::clamp(std::atoi(v.c_str()), 0, 3);
             return std::string();
         }},
        {"--xbox-effects", nullptr, 2, kAll, "add what only the Xbox game draws (the ground rush: litter and scrub by the walls)",
         [](Options& o, const std::string&) {
             o.xboxEffects = true;
             return std::string();
         }},
        {"--autopilot", nullptr, 2, kAll, "the AI drives your car too (to watch a race through to its finish)",
         [](Options& o, const std::string&) {
             o.autopilot = true;
             return std::string();
         }},
        {"--language", "ID", 2, kAll, "the game's text in this language (config/languages.toml: english, german...)",
         [](Options& o, const std::string& v) { return text(o.language, v); }},
        {"--brightness", "B", 2, kAll, "the game's BRIGHTNESS option, 0..1 (default 0.5: as drawn)",
         [](Options& o, const std::string& v) { return toFloat(v, o.brightness); }},
        {"--track-detail", "D", 2, kAll, "the game's TRACK DETAIL option, 0..1 (default 0.75): how far the track is drawn",
         [](Options& o, const std::string& v) { return toFloat(v, o.trackDetail); }},
        {"--no-shadows", nullptr, 2, kAll, "the game's SHADOWS option off: the cars' decal shadows only",
         [](Options& o, const std::string&) {
             o.noShadows = true;
             return std::string();
         }},
        {"--no-depth-of-field", nullptr, 2, kAll, "the game's DEPTH OF FIELD option off (the trackside TV shots)",
         [](Options& o, const std::string&) {
             o.depthOfField = false;
             return std::string();
         }},
        {"--force-depth-of-field", nullptr, 2, kAll, "the game's -rf switch: depth of field on every camera (to check it)",
         [](Options& o, const std::string&) {
             o.forceDepthOfField = true;
             return std::string();
         }},
        {"--second-view", "N", 2, kAll, "(testing) split the screen, the lower view following car N",
         [](Options& o, const std::string& v) {
             o.secondView = std::max(0, std::atoi(v.c_str()));
             return std::string();
         }},
        {"--split", nullptr, 2, kDriving, "(testing) a split-screen race: player 2 on the second pad",
         [](Options& o, const std::string&) {
             o.split = true;
             return std::string();
         }},
        {"--no-merge", nullptr, 2, kAll, "draw each track object on its own (not merged with its like: to compare)",
         [](Options& o, const std::string&) {
             o.noMerge = true;
             return std::string();
         }},
        {"--no-motion-blur", nullptr, 2, kAll, "the game's MOBLUR option off: no trails at speed or with nitro",
         [](Options& o, const std::string&) {
             o.motionBlur = false;
             return std::string();
         }},
        {"--no-widescreen", nullptr, 2, kAll, "the game's lens without its widescreen option",
         [](Options& o, const std::string&) {
             o.widescreen = false;
             return std::string();
         }},
        {"--debug", "VIEW", 2, kAll, "normals, uv, colour, shadow or uv2 instead of the shaded scene",
         [](Options& o, const std::string& v) {
             o.debugView = v == "normals"  ? gfx::DebugView::Normals
                           : v == "uv"     ? gfx::DebugView::TexCoords
                           : v == "colour" ? gfx::DebugView::VertexColour
                           : v == "shadow" ? gfx::DebugView::SecondTexture
                           : v == "uv2"    ? gfx::DebugView::SecondTexCoords
                                           : gfx::DebugView::Shaded;
             return o.debugView == gfx::DebugView::Shaded ? "unknown debug view: " + v : std::string();
         }},
        {"--ui-anchored", nullptr, 2, kDriving | kUi, "UI windows keep their 4:3 layout to the screen edges",
         [](Options& o, const std::string&) {
             o.uiAnchored = true;
             return std::string();
         }},
        {"--ui-scaled-text", nullptr, 2, kDriving | kUi, "UI text stretched with the layout",
         [](Options& o, const std::string&) {
             o.uiScaledText = true;
             return std::string();
         }},
        // Camera
        {"--yaw", "DEG", 3, kAll, "the orbiting camera's heading", [](Options& o, const std::string& v) {
             return toFloat(v, o.yawDegrees);
         }},
        {"--pitch", "DEG", 3, kAll, "its height angle", [](Options& o, const std::string& v) {
             return toFloat(v, o.pitchDegrees);
         }},
        {"--zoom", "F", 3, kAll, "its distance, relative to the framed one",
         [](Options& o, const std::string& v) { return toFloat(v, o.zoom); }},
        {"--at", "X,Y,Z", 3, kCar | kTrack | kUi, "look at this point (cm, as frames.csv gives it)",
         [](Options& o, const std::string& v) {
             const char* p = v.c_str();
             float xyz[3];
             for (float& f : xyz) {
                 char* end = nullptr;
                 f = std::strtof(p, &end);
                 if (end == p) return "not a point: " + v;
                 p = *end == ',' ? end + 1 : end;
             }
             o.lookAt = true;
             o.lookAtPoint = {xyz[0], xyz[1], xyz[2]};
             return std::string();
         }},
        {"--distance", "CM", 3, kAll, "its distance in cm", [](Options& o, const std::string& v) {
             return toFloat(v, o.distance);
         }},
        {"--orbit-camera", nullptr, 3, kDriving, "start on the orbiting camera (C switches)",
         [](Options& o, const std::string&) {
             o.orbitCamera = true;
             return std::string();
         }},
        // Capture
        {"--screenshot", "FILE", 4, kAll, "render a few frames, save the last as PNG, quit",
         [](Options& o, const std::string& v) { return text(o.screenshot, v); }},
        {"--record", "DIR", 4, kAll, "save frames (and F12 shots) there, with frames.csv",
         [](Options& o, const std::string& v) {
             o.recordFolder = v;
             if (o.recordFps <= 0) o.recordFps = 2;
             return std::string();
         }},
        {"--record-fps", "N", 4, kAll, "frames a second for --record (default 2; 30 for a video)",
         [](Options& o, const std::string& v) {
             const std::string error = toFloat(v, o.recordFps);
             o.recordFps = std::max(0.1f, o.recordFps);
             return error;
         }},
        {"--record-audio", "FILE", 4, kDriving, "save what is heard as a WAV",
         [](Options& o, const std::string& v) { return text(o.recordAudio, v); }},
        {"--record-input", "FILE", 4, kRace, "save the player's input as a replay (.jrp)",
         [](Options& o, const std::string& v) { return text(o.recordInput, v); }},
        // Driving and races
        {"--manual-gears", nullptr, 5, kDriving, "the game's AUTO-GEARS option off: shift with the gear keys",
         [](Options& o, const std::string&) {
             o.manualGears = true;
             return std::string();
         }},
        {"--hard-ai", nullptr, 5, kRace, "the game's A.I. DIFFICULTY option HARD", [](Options& o, const std::string&) {
             o.hardAi = true;
             return std::string();
         }},
        {"--kph", nullptr, 5, kDriving, "the HUD's speed in km/h", [](Options& o, const std::string&) {
             o.kph = true;
             return std::string();
         }},
        {"--hud-colour", "N", 5, kDriving, "the HUD colour, a [DialColour] of cardefs.txt (default: the car's own, the blue 5)",
         [](Options& o, const std::string& v) { return toInt(v, o.hudColour); }},
        {"--records", "FILE", 5, kDriving, "lap records, the game's SAVE/HS/USERDATA",
         [](Options& o, const std::string& v) { return text(o.records, v); }},
        {"--debug-hud", nullptr, 5, kDriving, "the viewer's simple HUD instead of the game's",
         [](Options& o, const std::string&) {
             o.debugHud = true;
             return std::string();
         }},
        {"--no-intro", nullptr, 5, kRace, "start on the chase camera, without the track intro (Enter skips it too)",
         [](Options& o, const std::string&) {
             o.intro = false;
             return std::string();
         }},
        {"--skip-intro", nullptr, 5, kRace, "the same as --no-intro",
         [](Options& o, const std::string&) {
             o.intro = false;
             return std::string();
         }},
        {"--controls", "FILE", 5, kDrive | kRace, "the bindings file (default: the user's, else the game's)",
         [](Options& o, const std::string& v) { return text(o.controls, v); }},
        {"--steering-sensitivity", "F", 5, kDrive | kRace, "the stick's steering sensitivity, 0..1",
         [](Options& o, const std::string& v) { return toFloat(v, o.stickSensitivity); }},
        {"--mute", nullptr, 5, kDriving, "no sound", [](Options& o, const std::string&) {
             o.mute = true;
             return std::string();
         }},
        {"--show-collision", nullptr, 5, kDriving, "the walls (red), hulls (yellow) and boxes (cyan) as lines",
         [](Options& o, const std::string&) {
             o.showCollision = true;
             return std::string();
         }},
        // Replay
        {"--from", "S", 6, kReplay, "simulate up to here without drawing", [](Options& o, const std::string& v) {
             return toFloat(v, o.from);
         }},
        {"--to", "S", 6, kReplay, "quit here", [](Options& o, const std::string& v) { return toFloat(v, o.to); }},
        {"--duration", "S", 6, kReplay, "quit this long after --from",
         [](Options& o, const std::string& v) {
             float d = 0;
             const std::string error = toFloat(v, d);
             if (o.to <= 0) o.to = -d;  // resolved after parsing (--to wins)
             return error;
         }},
    };
    return list;
}

const ModeInfo* findMode(const std::string& name) {
    for (const ModeInfo& m : kModes) {
        if (name == m.name) return &m;
    }
    return nullptr;
}

void printOverview(FILE* out) {
    std::fprintf(out, "usage: viewer <mode> [arguments] [options]   (viewer help <mode>: its options)\n\nModes:\n");
    for (const ModeInfo& m : kModes) {
        const std::string head = std::string(m.name) + " " + m.arguments;
        std::fprintf(out, "  %-22s %s\n", head.c_str(), m.summary);
    }
    std::fprintf(out,
                 "\nThe install is given once with --game DIR and remembered.\n"
                 "Keys: Esc quits, F12 saves a screenshot, H hides the HUD, C switches camera when driving,\n"
                 "Enter skips a race's intro.\n");
}

void printMode(FILE* out, const ModeInfo& m) {
    std::fprintf(out, "usage: viewer %s %s [options]\n  %s\n", m.name, m.arguments, m.summary);
    for (int g = 0; g < int(std::size(kGroups)); ++g) {
        bool header = false;
        for (const OptionSpec& s : specs()) {
            if (s.group != g || !(s.modes & bit(m.mode))) continue;
            if (!header) std::fprintf(out, "\n%s:\n", kGroups[g]);
            header = true;
            const std::string head = std::string(s.name) + (s.argument ? std::string(" ") + s.argument : "");
            std::fprintf(out, "  %-26s %s\n", head.c_str(), s.help);
        }
    }
}

} // namespace

bool parseOptions(int argc, char** argv, Options& o, int& exitCode) {
    if (argc < 2) {
        printOverview(stderr);
        exitCode = 2;
        return false;
    }
    const std::string first = argv[1];
    if (first == "help" || first == "--help" || first == "-h") {
        const ModeInfo* m = argc > 2 ? findMode(argv[2]) : nullptr;
        if (m) {
            printMode(stdout, *m);
        } else {
            printOverview(stdout);
        }
        exitCode = 0;
        return false;
    }
    const ModeInfo* mode = findMode(first);
    if (!mode) {
        std::fprintf(stderr, "unknown mode '%s'\n\n", first.c_str());
        printOverview(stderr);
        exitCode = 2;
        return false;
    }
    o.mode = mode->mode;
    auto fail = [&](const std::string& message) {
        std::fprintf(stderr, "viewer %s: %s (viewer help %s: its options)\n", mode->name, message.c_str(), mode->name);
        exitCode = 2;
        return false;
    };

    std::vector<std::string> positional;
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--help" || a == "-h") {
            printMode(stdout, *mode);
            exitCode = 0;
            return false;
        }
        if (a.rfind("--", 0) != 0) {
            positional.push_back(a);
            continue;
        }
        const auto& list = specs();
        const auto spec = std::find_if(list.begin(), list.end(), [&](const OptionSpec& s) { return a == s.name; });
        if (spec == list.end()) return fail("unknown option " + a);
        if (!(spec->modes & bit(o.mode))) return fail(a + " does not apply to this mode");
        std::string value;
        if (spec->argument) {
            if (i + 1 >= argc) return fail(a + " needs " + spec->argument);
            value = argv[++i];
        }
        const std::string error = spec->apply(o, value);
        if (!error.empty()) return fail(a + ": " + error);
    }

    // The mode's own arguments.
    const size_t needed = o.mode == Mode::Car ? 0 : o.mode == Mode::Drive ? 2 : 1;
    const size_t allowed = o.mode == Mode::Car ? 1 : needed;
    if (positional.size() < needed || positional.size() > allowed)
        return fail("expected " + std::string(mode->arguments));
    switch (o.mode) {
        case Mode::Car:
            if (!positional.empty()) o.car = core::toLower(positional[0]);
            break;
        case Mode::Track:
            o.track = positional[0];
            break;
        case Mode::Drive:
            o.car = core::toLower(positional[0]);
            o.track = positional[1];
            break;
        case Mode::Race:
            if (const std::string e = toInt(positional[0], o.arcade); !e.empty() || o.arcade <= 0) {
                return fail("not a race number: " + positional[0]);
            }
            break;
        case Mode::Replay:
            o.replay = positional[0];
            break;
        case Mode::Ui:
            o.uiWindow = positional[0];
            break;
    }

    // --to wins over --duration (stored as -d until now).
    if (o.to < 0) o.to = o.from - o.to;
    if (o.from < 0 || (o.to > 0 && o.to <= o.from)) return fail("--to must come after --from");
    exitCode = 0;
    return true;
}

play::ScreenSettings screenSettings(const Options& o) {
    play::ScreenSettings s;
    s.gameDir = o.gameDir;
    s.windowWidth = o.windowWidth;
    s.windowHeight = o.windowHeight;
    s.layoutAspect = 16.0f / 9.0f;  // as the game's (a wider window: the races widened)
    s.uiWindow = o.uiWindow;
    s.uiAnchored = o.uiAnchored;
    s.uiScaledText = o.uiScaledText;
    s.kph = o.kph;
    s.hudColour = o.hudColour;
    s.records = o.records;
    s.debugHud = o.debugHud;
    return s;
}

} // namespace viewer
