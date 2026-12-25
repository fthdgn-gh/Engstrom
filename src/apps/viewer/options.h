#pragma once

// The viewer's command line: a mode (what to show) and its options, grouped
// as `viewer help` prints them. Each option belongs to the modes it makes
// sense in; giving it to another mode is an error.
//
//   viewer car [name]            a car alone (Left/Right: the next car)
//   viewer track <name>          a track (Left/Right: the next route)
//   viewer drive <car> <track>   drive a car on a track, no race
//   viewer race <n>              arcade race n, as the game runs it
//   viewer replay <file.jrp>     a recorded race again
//   viewer ui <window>           a UI window of ui.dat over a car or a track

#include "core/math.h"
#include "game/race/player_input.h"
#include "gfx/device.h"
#include "play/screen_settings.h"

#include <string>

namespace viewer {

enum class Mode { Car, Track, Drive, Race, Replay, Ui };

struct Options {
    Mode mode = Mode::Car;

    // Game: the install, the mods.
    std::string gameDir;  // --game DIR (remembered; see startup.h)
    std::string modsDir;  // --mods DIR (default: mods/ next to the viewer)
    bool mods = true;     // --no-mods: the game as it is

    // What is shown.
    std::string car;                 // car: its name; track, ui: --car (on the track's pole); drive: the first argument
    std::string track;               // track: its name; drive: the second argument; ui: --track
    int route = 0;                   // --route n
    bool freeRoam = false;           // --free-roam: the whole district, all its routes at once
    std::string timeOfDay = "noon";  // --time morn|noon|eve|night
    std::string weather;             // --weather: a preset of config/weather.toml (default: the race's, else Clear)
    int paint = -1;                  // --paint n: a palette entry of cardefs.txt (-1: the car's own colour)
    int arcade = 0;                  // race: arcaderaces.txt's race number (replay: the replay's)
    std::string replay;              // replay: the .jrp file
    std::string uiWindow;            // ui: ui.dat windows\<name>.ui
    bool wet = false;                // set from the race and the weather preset, not by an option

    // Display.
    int windowWidth = 1280, windowHeight = 720;  // --window WxH
    bool widescreen = true;                      // --no-widescreen: the game's lens without its widescreen option
    bool xboxEffects = false;                    // --xbox-effects: the Xbox game's effects the PC game never draws
    bool autopilot = false;                      // --autopilot: the AI drives the player's car
    bool motionBlur = true;                      // --no-motion-blur: the game's MOBLUR option off
    bool depthOfField = true;                    // --no-depth-of-field: the game's DOF option off
    bool forceDepthOfField = false;              // --force-depth-of-field: the game's -rf switch
    int secondView = -1;
    bool split = false;  // --split: (testing) a split-screen race, player 2 on the second pad // --second-view N:
                         // (testing) a split screen, its lower view on car N
    int reflection = 2;  // --reflection 0..3: the game's REFLECTION option (how often the cars' reflections update)
    gfx::DebugView debugView = gfx::DebugView::Shaded;  // --debug normals|uv|colour|shadow|uv2
    bool uiAnchored = false;    // --ui-anchored: the window's 4:3 layout kept to the screen edges
    bool uiScaledText = false;  // --ui-scaled-text: text stretched with the layout, not at its own size

    // Camera: the viewer's orbiting camera.
    float yawDegrees = 35.0f;    // --yaw
    float pitchDegrees = 15.0f;  // --pitch
    float zoom = 1.0f;           // --zoom: distance relative to the framed one
    bool lookAt = false;         // --at x,y,z: look at this point (a frames.csv position) ...
    core::Vec3 lookAtPoint;
    float distance = 0;        // ... from --distance cm (0: as framed)
    bool orbitCamera = false;  // --orbit-camera: start driving on it instead of the game's chase camera

    // Capture.
    std::string screenshot;                     // --screenshot FILE: render a few frames, save one, quit
    std::string recordFolder = "out/captures";  // --record DIR: F12 shots and recorded frames
    float recordFps = 0;                        // --record-fps n (0: F12 only)
    std::string recordAudio;                    // --record-audio FILE.wav: what is heard
    std::string recordInput;                    // --record-input FILE.jrp: the player's input as a replay

    // Driving and races.
    bool kph = false;           // --kph: the HUD's speed in km/h (default mph, as the game)
    bool manualGears = false;   // --manual-gears: AUTO-GEARS off
    bool hardAi = false;        // --hard-ai: A.I. DIFFICULTY HARD
    float brightness = 0.5f;    // --brightness B: the BRIGHTNESS option, 0..1
    std::string language;       // --language ID: the game's text in that language (default English)
    float trackDetail = 0.75f;  // --track-detail D: the TRACK DETAIL option, 0..1
    bool noShadows = false;     // --no-shadows: the SHADOWS option off (no projected shadows)
    bool noMerge = false;       // --no-merge: track objects drawn each on its own (scene::TrackBatches)
    int hudColour = -1;         // --hud-colour n: a [DialColour] of cardefs.txt; -1 the car record's own
    std::string records;        // --records FILE: lap records in the game's format (SAVE/HS/USERDATA)
    bool debugHud = false;      // --debug-hud: the viewer's own HUD instead of the game's
    bool intro = true;          // --no-intro: start on the chase camera
    std::string controls;       // --controls FILE: the user's bindings
    float stickSensitivity = game::PlayerInput::kDefaultStickSensitivity;  // --steering-sensitivity 0..1
    bool mute = false;                                                     // --mute
    bool showCollision = false;                                            // --show-collision: walls and hulls as lines

    // Replay: a part of it (seconds since the race was set up).
    float from = 0;  // --from
    float to = 0;    // --to, or --from + --duration; 0: to its end

    // Modes that drive a car: drive, race, replay.
    bool driving() const { return mode == Mode::Drive || mode == Mode::Race || mode == Mode::Replay; }
};

// Parses the command line. Returns true to run; false after printing help
// (`exitCode` 0) or an error with the mode's usage (`exitCode` 2).
bool parseOptions(int argc, char** argv, Options& out, int& exitCode);

// What the race's screens take from the command line.
play::ScreenSettings screenSettings(const Options& o);

} // namespace viewer
