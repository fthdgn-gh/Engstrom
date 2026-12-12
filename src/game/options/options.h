#pragma once

// The player's options: the OPTIONS pages' settings with the game's
// defaults (docs/formats/front-end.md, "Options"). The port keeps them in
// its own settings.toml in the user's settings folder (the game keeps the
// graphics in reg.cf1 and the rest in the profile); on the first run the
// graphics start from the game's reg.cf1 when there is one.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace game {

struct Options {
    // AUDIO: volumes 0..1.
    float music = 0.9f, sfx = 0.75f, speech = 1.0f;
    // SOUNDTRACKS: the music bank's tracks not to play (their names, track01
    // ...); new tracks start ticked, as the game's.
    std::vector<std::string> soundtracksOff;
    // GAME.
    bool autoGears = true;
    bool trackMap = true;
    bool kph = false;  // UNITS: the game's default is MPH for English, KPH otherwise
    bool driverAids = true;
    int aiDifficulty = 0;  // 0 NORMAL, 1 HARD
    float steeringSensitivity = 0.5f;
    // GRAPHICS (the game's RESET TO DEFAULTS for a common card: its tier 3).
    float brightness = 0.5f;
    float trackDetail = 0.75f;
    bool shadows = true;
    int reflections = 2;  // 0 OFF, 1 LOW, 2 MED, 3 HI
    bool motionBlur = true;
    bool lightFlares = true;  // the GLOW option: the glow and the exposure
    bool depthOfField = true;
    // The window: its size (0: the port's 1280 x 720), full screen or not,
    // and the game's widescreen option (its lenses for 16:9).
    int windowWidth = 0, windowHeight = 0;
    bool fullscreen = false;
    bool widescreen = true;
    // Engstrom's: on a screen wider than 16:9, the menus' side bars glow
    // with the colours of the menu between them (false: black).
    bool sideGlow = true;
    // Engstrom's ANTI-ALIASING: multisampling of the window's frames, 0 off
    // (the game's default) or 2, 4 or 8 samples.
    int antialiasing = 0;
    // Races by touch (docs/port/touch.md): the keys on screen while touch
    // is in use; steering by "tilt" (the phone turned like a wheel), a
    // slide "pad" or "buttons" (input::TouchSteering); their look
    // "juiced", "neon" or "tuner" (play::TouchStyle).
    bool touchKeys = true;
    std::string touchSteering = "tilt";
    std::string touchStyle = "juiced";
    // STEERING WHEEL.
    bool useWheel = false;
    bool speedDependentSteering = true;
    // The game's setup tool's MULTI-TURN WHEEL (off): a wheel that turns
    // more than once lock to lock, taken linearly. No page shows it.
    bool multiTurnWheel = false;
    bool forceFeedback = true;
    float forceFeedbackStrength = 0.5f;
    // Split screen's player 2 (kept beside player 1's in their profile,
    // docs/formats/split-screen.md): AUTO-GEARS, and USE FORCE FEEDBACK
    // with its strength (their pad's rumble). No PC page shows them.
    bool secondAutoGears = true;
    bool secondForceFeedback = true;
    float secondForceFeedbackStrength = 0.5f;
    // Their own USE SPEED DEPENDENT STEERING and steering SENSITIVITY (the
    // game keeps one per player; USE STEERING WHEEL is shared).
    bool secondSpeedDependentSteering = true;
    float secondSteeringSensitivity = 0.5f;
    // Player 2's CONTROLS without a driver in use (with one: player 1's
    // profile keeps them): the preset and HOLD BRAKE TO REVERSE.
    std::string secondControlsPreset = "classic";
    std::optional<bool> secondBrakeReverses;
    // The language (config/languages.toml's id); empty: as the game is set
    // up (its own setting), else English.
    std::string language;
    // The original game's profile whose progress the port reads (its name);
    // empty: the only one there is.
    std::string profile;
    // CONTROLS: the preset driven with (the port's page: classic, modern,
    // custom...; play::controlsPresets).
    std::string controlsPreset = "classic";
    // Its HOLD BRAKE TO REVERSE row; none: the preset's.
    std::optional<bool> brakeReverses;
    // VOICE: device names, "none" for none.
    std::string voiceInput = "none", voiceOutput = "none";
    // ONLINE: the GameSpy-protocol servers' domain (the original's was
    // gamespy.com, now gone); empty: none set, online play offers to set it.
    std::string onlineDomain;
};

// The options a settings file sets, over `base` (the defaults); keys it
// does not know are skipped. Throws core::ParseError on a malformed file.
Options parseOptions(const std::string& text, const std::string& source, const Options& base = {});
// The settings file for `options` (TOML, sections by page).
std::string writeOptions(const Options& options);

// The graphics of the game's reg.cf1 (%APPDATA%\THQ\Juiced\reg.cf1; docs/
// formats/startup.md, "Settings"), applied to `options`. False (and
// nothing changed) when the data is not such a file.
bool applyGameGraphics(const std::string& regCf1, Options& options);

// The rest of the game's options from a profile's settings.dat (a section
// of juicey.dat; docs/formats/saves.md, "settings.dat"): the volumes, the
// GAME page, the STEERING WHEEL page, VOICE. False (and nothing changed)
// when the data is too short to be one.
bool applyGameSettings(const std::vector<uint8_t>& settingsDat, Options& options);
// The same fields of `options` written into a profile's settings.dat, the
// rest of it kept (a text field's leftovers too, when its text is the
// same). False (and nothing changed) when the data is too short to be one.
bool storeGameSettings(const Options& options, std::vector<uint8_t>& settingsDat);

} // namespace game
