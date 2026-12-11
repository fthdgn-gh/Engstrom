// Engstrom: the game. Boots the front end as the original does and runs it
// (docs/port/frontend.md). Usage: engstrom [--game DIR] [--window WxH]
// [--first WINDOW] [--shots DIR]; the install is given once and remembered.
// F12 saves a screenshot in screenshots/ next to the executable; --shots
// saves the screen twice a second (for looking at it later);
// --autopilot and --no-intro are for testing races; --no-exposure turns off
// the game's exposure in races (whether the game runs it there is open).

#include "assets/car/car_package.h"
#include "assets/frontend/game_text.h"
#include "assets/frontend/languages.h"
#include "audio/output.h"
#include "career_text.h"
#include "core/config_file.h"
#include "core/folders.h"
#include "core/game_files.h"
#include "core/layers.h"
#include "core/log.h"
#include "core/png.h"
#include "core/text.h"
#include "front_end.h"
#include "frontend/flow.h"
#include "gfx/device.h"
#include "input/actions.h"
#include "input/prompt_device.h"
#include "input/touch_gestures.h"
#include "menu_stats.h"
#include "platform/platform.h"
#include "play/controls_preset.h"
#include "play/player_controls.h"
#include "play/prompt_pictures.h"
#include "play/showroom_view.h"
#include "scene/ui/ui_screen.h"
#if ENGSTROM_DEV_TOOLS
#include "key_script.h"
#endif
#include "play/attract_race.h"
#include "play/error_screen.h"
#include "play/game_folder.h"
#include "play/mods_screen.h"
#include "play/race_setup.h"
#include "play/track_session.h"
#include "play/ui_keys.h"
#include "profile_store.h"
#include "settings_file.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <thread>
#include <cstdlib>
#include <ctime>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#ifdef __PROSPERO__
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#ifdef __APPLE__
#include <TargetConditionals.h>
#endif
#if defined(__ANDROID__) || (defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
// Android and iOS start the program from SDL's side: main below becomes
// SDL_main, which SDL's activity (Android) or app delegate (iOS) calls.
#include <SDL3/SDL_main.h>
#endif

namespace {

struct Args {
    std::string game;
    int width = 1280, height = 720;
    bool windowGiven = false;          // --window: that size, in a window (the options' display aside)
    std::string first = "disclaimer";  // the window the front end opens first
    std::string shots;                 // a folder for screenshots, twice a second
    bool autopilot = false;            // (testing) the AI drives the player's car
    bool intro = true;                 // (testing) false: races start without their track intro
    bool mute = false;                 // (testing) no sound out (everything still plays)
    bool diagnostics = false;          // (testing) the log's diagnostics on (core/log.h)
    bool uiAnchored = false;           // (testing) the windows' 4:3 layout kept to the screen edges
    bool uiScaledText = false;         // (testing) UI text stretched with the layout, not at its own size
    std::string padPrompts;            // (testing) a pad's prompts whatever is used: letters, letters-mirrored, shapes
    bool exposure = true;              // the game's exposure in races (play::Exposure; open whether it runs)
    std::string keys;                  // (testing) scripted key presses (engstrom::KeyScript)
    float attractIdle = 100.0f;        // seconds on the title screen before the attract demo (testing: --attract-idle)
    bool showMirror = false;           // (testing) a race shows the puddles' mirror in a corner
    bool passesWhenPaused = false;     // (testing) dev.toml [race] passes-when-paused
    std::string settings;              // the user's folder instead of the usual one (platform::settingsFolder)
    // (testing) the LAN game's ports, to run two copies on one machine: this
    // copy's search and game ports and the search port it searches towards.
    std::optional<engstrom::LanGame::Ports> lanPorts;
    uint32_t onlineServersAt = 0;  // (dev) every online server's name taken to be this address
};

bool parseArgs(int argc, char** argv, Args& a) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        const bool hasValue = i + 1 < argc;
        if (arg == "--game" && hasValue) {
            a.game = argv[++i];
        } else if (arg == "--window" && hasValue) {
            if (std::sscanf(argv[++i], "%dx%d", &a.width, &a.height) != 2) return false;
            a.windowGiven = true;
        } else if (arg == "--no-exposure") {
            a.exposure = false;
        } else if (arg == "--settings" && hasValue) {
            a.settings = argv[++i];
#if ENGSTROM_DEV_TOOLS
            // Testing: not in a release build (docs/port/building.md, "Developer tools").
        } else if (arg == "--first" && hasValue) {
            a.first = argv[++i];
        } else if (arg == "--shots" && hasValue) {
            a.shots = argv[++i];
        } else if (arg == "--autopilot") {
            a.autopilot = true;
        } else if (arg == "--pad-prompts" && hasValue) {
            a.padPrompts = argv[++i];
        } else if (arg == "--mute") {
            a.mute = true;
        } else if (arg == "--diagnostics") {
            a.diagnostics = true;
        } else if (arg == "--ui-anchored") {
            a.uiAnchored = true;
        } else if (arg == "--ui-scaled-text") {
            a.uiScaledText = true;
        } else if (arg == "--no-intro") {
            a.intro = false;
        } else if (arg == "--keys" && hasValue) {
            a.keys = argv[++i];
        } else if (arg == "--attract-idle" && hasValue) {
            a.attractIdle = std::strtof(argv[++i], nullptr);
        } else if (arg == "--show-mirror") {
            a.showMirror = true;
        } else if (arg == "--lan-ports" && hasValue) {
            unsigned search = 0, game = 0, to = 0;
            if (std::sscanf(argv[++i], "%u,%u,%u", &search, &game, &to) != 3) return false;
            const float fail = a.lanPorts ? a.lanPorts->failSendsAfter : -1.0f;
            a.lanPorts = engstrom::LanGame::Ports{uint16_t(search), uint16_t(game), uint16_t(to), fail};
        } else if (arg == "--online-servers" && hasValue) {
            unsigned b[4] = {};
            if (std::sscanf(argv[++i], "%u.%u.%u.%u", &b[0], &b[1], &b[2], &b[3]) != 4) return false;
            a.onlineServersAt = b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3];
        } else if (arg == "--lan-fail-sends" && hasValue) {
            if (!a.lanPorts) a.lanPorts = engstrom::LanGame::Ports{};
            a.lanPorts->failSendsAfter = std::strtof(argv[++i], nullptr);
#endif
        } else {
            return false;
        }
    }
    return true;
}

// Whether a key, a gamepad button or a joystick button is down.
bool anyDown(const platform::Devices& d) {
    if (std::any_of(d.keys.begin(), d.keys.end(), [](bool k) { return k; })) return true;
    for (const platform::Gamepad& g : d.gamepads) {
        if (std::any_of(g.buttons.begin(), g.buttons.end(), [](bool b) { return b; })) return true;
    }
    for (const platform::Joystick& j : d.joysticks) {
        if (std::any_of(j.buttons.begin(), j.buttons.end(), [](bool b) { return b; })) return true;
    }
    return false;
}

// The keys pressed this frame that type (the name keyboard): letters (with
// SHIFT upper case), digits, space and backspace.
void typeKeys(const platform::Devices& d, std::array<bool, size_t(platform::Key::Count)>& wasDown,
              engstrom::FrontEnd& frontEnd) {
    using platform::Key;
    const auto pressed = [&](Key k) {
        const size_t i = size_t(k);
        const bool now = i < d.keys.size() && d.keys[i];
        const bool fresh = now && !wasDown[i];
        wasDown[i] = now;
        return fresh;
    };
    const auto down = [&](Key k) { return size_t(k) < d.keys.size() && d.keys[size_t(k)]; };
    const bool shift = down(Key::LeftShift) || down(Key::RightShift);
    frontEnd.setShiftHeld(shift);
    for (int i = 0; i < 26; ++i) {
        if (pressed(Key(int(Key::A) + i))) frontEnd.type(char((shift ? 'A' : 'a') + i));
    }
    for (int i = 0; i < 10; ++i) {
        if (pressed(Key(int(Key::Num0) + i))) frontEnd.type(char('0' + i));
    }
    if (pressed(Key::Space)) frontEnd.type(' ');
    if (pressed(Key::Backspace)) frontEnd.type('\b');
}

// `folder`'s dev.toml (a console has no command line): [log] diagnostics =
// true, and in a build with the developer tools [race] exposure = false
// (as --no-exposure) and show-mirror = true (as --show-mirror).
void readDevFile(const std::string& folder, Args& a) {
    const auto data = core::GameFiles::readFile(folder + "dev.toml");
    if (!data) return;
    try {
        const toml::table dev = core::parseConfig(std::string(data->begin(), data->end()), "dev.toml");
        if (dev["log"]["diagnostics"].value_or(false)) a.diagnostics = true;
#if ENGSTROM_DEV_TOOLS
        if (!dev["race"]["exposure"].value_or(true)) a.exposure = false;
        if (dev["race"]["show-mirror"].value_or(false)) a.showMirror = true;
        if (dev["race"]["passes-when-paused"].value_or(false)) a.passesWhenPaused = true;
#endif
    } catch (const std::exception& e) {
        core::logWarning(e.what());
    }
}

enum class SessionEnd { Quit, ModsChanged };

// What a run of the front end is given: kept from one run to the next.
struct Session {
    Args& args;
    play::ScreenSettings& settings;
    platform::Window& window;
    gfx::Device& device;
    std::string programFolder;
    std::string settingsDir;
    game::Options& options;
    bool freshOptions = false;  // settings.toml was made new this start
    std::string modsProblem{};  // the mods failed the last run: why (the main menu says so)
    std::chrono::steady_clock::time_point start{};
    bool started = false;
#if ENGSTROM_DEV_TOOLS
    engstrom::KeyScript* keyScript = nullptr;  // (testing) --keys, on through every run
#endif
};

// The port's own files and the mods the user folder's mods/ loads
// (core/mod_tree.h): set as the layers every file is read through. No
// `settingsDir`: no mods.
void useMods(const std::string& programFolder, const std::string& settingsDir) {
    core::Layers layers;
    layers.portDir = programFolder;
    if (!settingsDir.empty()) {
        // J1CustomCars' .j1car packages put in mods/ become mods first
        // (assets/car/car_package.h; the port's config read for the
        // game's car ids).
        core::Layers base;
        base.portDir = programFolder;
        core::setLayers(std::move(base));
        assets::importCarPackages(settingsDir + "mods", nullptr);
        std::vector<std::string> warnings;
        layers.mods = core::findMods(settingsDir + "mods", &warnings);
        for (const std::string& w : warnings) core::logWarning("mods: " + w);
        for (const core::Mod& m : layers.mods) core::logInfo("mod: " + m.path + " (" + m.name + ")");
    }
    core::setLayers(std::move(layers));
}

// The front end, from args.first, until the game is quit or the MODS screen
// changes the mods: everything read from files is made here and goes with it.
SessionEnd runSession(Session& session) {
    Args& args = session.args;
    play::ScreenSettings& settings = session.settings;
    platform::Window* const window = &session.window;
    gfx::Device* const device = &session.device;
    const std::string& programFolder = session.programFolder;
    const std::string& settingsDir = session.settingsDir;
    game::Options& options = session.options;
    const bool freshOptions = session.freshOptions;
    frontend::Flow flow;
    // The port's flow, then each mod's: each changes what it names.
    const auto flowFiles = core::GameFiles::readConfigLayers("frontend.toml");
    if (flowFiles.empty()) throw std::runtime_error("no config/frontend.toml next to the executable");
    // The MODS screen is the way out of a mod: no mod changes it, its
    // messages, the main menu's way to it, or what the main menu is.
    flow.add(flowFiles[0].text, flowFiles[0].source);
    flow.lock("window", "mods_bg");
    flow.lock("window", "mods");
    flow.lock("message", "mods_failed");
    flow.lock("message", "mods_write_failed");
    flow.lock("window", "menu", "mods");
    flow.lock("window", "menu", {}, "kind");
    flow.lock("window", "menu", {}, "menu");
    for (size_t i = 1; i < flowFiles.size(); ++i) flow.add(flowFiles[i].text, flowFiles[i].source, true);
    core::GameFiles files(settings.gameDir);
    files.mount("scripts.dat");
    // The language everything is read in: the options', else the original
    // game's own setting, else English.
    {
        const std::vector<assets::Language> languages = assets::loadLanguages();
        const int own = engstrom::gameLanguageSetting();
        assets::setLanguage(!options.language.empty() ? assets::findLanguage(languages, options.language)
                            : own >= 0                ? assets::findLanguage(languages, own)
                                                      : assets::englishLanguage());
        // The game's UNITS default: MPH in English, KPH in the others.
        if (freshOptions && assets::language().id != "english") {
            options.kph = true;
            engstrom::saveOptions(settingsDir, options);
        }
    }
    const std::vector<std::string> strings = assets::readGameText(files);
    // The menus' bindings: the machine's until the driver's are known (below).
    input::Actions ui(input::loadControls(files, input::userControlsFile("", settingsDir), assets::language().letter),
                      "UI");
    // The prompts' device: the last used, keyboard or a pad (or, testing,
    // a pad of the layout --pad-prompts names); the windows' key prompts
    // show its pictures (docs/port/frontend.md, "Prompts").
    input::PromptDeviceTracker promptTracker;
    size_t padsBefore = 0;  // the pads connected at the last frame
    // When the controllers were last arranged or joined again (the Switch's
    // Joy-Cons): fewer pads for a moment then is not a pad lost.
    double arrangedAt = -100.0;
    input::PromptDevice forcedPrompts;
    const bool promptsForced = !args.padPrompts.empty();
    if (promptsForced) {
        forcedPrompts.pad = true;
        forcedPrompts.family = args.padPrompts == "shapes"             ? platform::GamepadFamily::Shapes
                               : args.padPrompts == "letters-mirrored" ? platform::GamepadFamily::LettersMirrored
                                                                       : platform::GamepadFamily::Letters;
    }
    const auto promptDevice = [&]() -> const input::PromptDevice& {
        return promptsForced ? forcedPrompts : promptTracker.device();
    };
    // The player's controls: the driver's own (their profile's engstrom.dat),
    // else the machine's.
    play::PlayerControls playerControls(settingsDir, options);
    // Split screen's player 2's, kept apart (their own section of player 1's profile).
    play::PlayerControls secondControls(settingsDir, options, 1);
    // From the player's controls (the preset's driving keys for the crew
    // panel's pictures); again as each race starts (OPTIONS may change it).
    std::unique_ptr<play::PromptPictures> promptPictures;
    const auto makePromptPictures = [&] {
        promptPictures = std::make_unique<play::PromptPictures>(playerControls.load(files), programFolder);
    };
    makePromptPictures();
    scene::UiScreen::setPromptPictures([&](const std::string& texture) {
        // The MODS screen's ticks, else a prompt for the device in use.
        if (std::string tick = play::ModsScreen::picture(texture, programFolder); !tick.empty()) return tick;
        return promptPictures->picture(texture, promptDevice());
    });
    // The options saved (and into the driver's profile, below); the menus'
    // bindings read again (the driver, or their controls, may have changed).
    std::function<void()> storeProfileOptions;
    const auto saveOptions = [&] {
        engstrom::saveOptions(settingsDir, options);
        if (storeProfileOptions) storeProfileOptions();
        ui = input::Actions(playerControls.load(files), "UI");
    };
    play::ControlsScreen controlsScreen(files, playerControls, window->devices(), strings);
    engstrom::FrontEnd frontEnd(*device, settings, std::move(flow), std::move(strings), args.first, options,
                                saveOptions);
    frontEnd.setControlsScreen(&controlsScreen);
    if (!settingsDir.empty()) frontEnd.setModsFolder(settingsDir + "mods", programFolder);
    if (!session.modsProblem.empty()) frontEnd.modsFailed(std::exchange(session.modsProblem, {}));
    frontEnd.setPromptPad(promptDevice().pad);
    // Split screen: the devices (SPLITSCREEN, PRESS START) and the menus'
    // maps for each player's own devices.
    frontEnd.setDevices(&window->devices());
    if (args.lanPorts) frontEnd.setLanPorts(*args.lanPorts);
    if (args.onlineServersAt) frontEnd.setOnlineServersAt(args.onlineServersAt);
    frontEnd.setOnlineDomain(options.onlineDomain, [&](const std::string& domain) {
        options.onlineDomain = domain;
        saveOptions();
    });
    frontEnd.setTouch(window->devices().touchscreen);
    frontEnd.setUiControls([&] { return playerControls.load(files); });
    frontEnd.setControllerArranger(
        [&](int players) {
            arrangedAt = window->timeSeconds();
            const bool arranged = window->arrangeControllers(players);
            arrangedAt = window->timeSeconds();  // (the controller screen takes a while)
            return arranged;
        },
        [&] {
            window->rejoinControllers();
            arrangedAt = window->timeSeconds();
        });
    // OPTIONS' DISPLAY: the window changed at once; drawn at its new size.
    int desktopWidth = 0, desktopHeight = 0;
    platform::desktopSize(desktopWidth, desktopHeight);
    frontEnd.setDisplay(
        [&](const game::Options& o) {
            const int width = o.windowWidth > 0 ? o.windowWidth : 1280;
            const int height = o.windowHeight > 0 ? o.windowHeight : 720;
            window->setDisplay(width, height, o.fullscreen);
            args.width = width, args.height = height;
            if (o.fullscreen) {
                int w = 0, h = 0;
                window->pixelSize(w, h);
                if (w > 0 && h > 0) args.width = w, args.height = h;
            }
            settings.windowWidth = args.width;
            settings.windowHeight = args.height;
            settings.widescreen = o.widescreen;
            core::logInfo("display: " + std::to_string(args.width) + " x " + std::to_string(args.height) +
                          (o.fullscreen ? ", full screen" : ", a window"));
        },
        desktopWidth, desktopHeight, platform::displayChangeable());
    frontEnd.setLanguages(assets::installedLanguages(files));
    // The player's arcade progress, read from the original game's profile
    // (the one last chosen, or the only one), and the profile manager's.
    engstrom::ProfileStore profiles(settingsDir);
    // The profile in use: the one last chosen, else the only one; none
    // after it is deleted, until one is chosen or made.
    std::string current = options.profile;
    if (current.empty() && profiles.names().size() == 1) current = profiles.names()[0];
    if (const auto save = profiles.readArcade(current)) frontEnd.loadArcadeSave(*save);
    // A driver taken up: their options, as the game's profile load reads
    // them (docs/formats/saves.md, "settings.dat").
    const auto takeUp = [&](const std::string& name) {
        current = name;
        options.profile = name;
        if (const auto own = profiles.settings(name); own && game::applyGameSettings(*own, options)) {
            frontEnd.optionsChanged();
        }
        saveOptions();
    };
    // ... and written back into their profile when they change (the game
    // saves the profile as OPTIONS is left): only what changed, so a
    // profile of the game's is copied only then.
    storeProfileOptions = [&] {
        if (current.empty()) return;
        const auto before = profiles.settings(current);
        if (!before) return;
        // The profile's options as the port reads them, written the same
        // way: a byte the reading evens out (a flag of 2, an empty voice)
        // is no change.
        game::Options held = options;
        std::vector<uint8_t> was = *before, after = *before;
        if (!game::applyGameSettings(*before, held) || !game::storeGameSettings(held, was)) return;
        if (game::storeGameSettings(options, after) && after != was) profiles.writeSettings(current, after);
    };
    engstrom::FrontEnd::ProfileActions actions;
    actions.names = [&] { return profiles.names(); };
    actions.load = [&](const std::string& name) {
        const auto save = profiles.readArcade(name);
        if (!save) return false;
        frontEnd.loadArcadeSave(*save);
        takeUp(name);
        return true;
    };
    actions.exists = [&](const std::string& name) { return profiles.exists(name); };
    actions.create = [&](const std::string& name, const std::string& crew, int logo, int phone,
                         const assets::ArcadeSave& arcade, const std::vector<uint8_t>& career) {
        // UNITS as the game sets a new driver's: MPH in English, else KPH.
        const bool kph = assets::language().id != "english";
        if (!profiles.create({name, crew, logo, phone, career, kph}, arcade)) return false;
        frontEnd.loadArcadeSave(arcade);
        takeUp(name);
        return true;
    };
    actions.remove = [&](const std::string& name) {
        if (!profiles.remove(name)) return false;
        if (core::toLower(name) == core::toLower(current)) {
            current.clear();
            options.profile.clear();
            saveOptions();
        }
        return true;
    };
    frontEnd.setProfiles(std::move(actions), current);
    // The online account: in the profile in use's settings.dat, as the game keeps it.
    frontEnd.setOnlineAccountStore(
        {[&] {
             const auto own = current.empty() ? std::nullopt : profiles.settings(current);
             return own ? assets::readOnlineAccount(*own) : assets::OnlineAccount{};
         },
         [&](const assets::OnlineAccount& account) {
             auto own = current.empty() ? std::nullopt : profiles.settings(current);
             return own && assets::writeOnlineAccount(*own, account) && profiles.writeSettings(current, *own);
         },
         [&] {
             const auto own = current.empty() ? std::nullopt : profiles.settings(current);
             return own ? assets::readOnlineArcade(*own) : assets::OnlineArcadeChoices{};
         },
         [&](const assets::OnlineArcadeChoices& choices) {
             auto own = current.empty() ? std::nullopt : profiles.settings(current);
             return own && assets::writeOnlineArcade(*own, choices) && profiles.writeSettings(current, *own);
         },
         [&] {
             const auto own = current.empty() ? std::nullopt : profiles.settings(current);
             return own ? assets::readOnlineCareer(*own) : assets::OnlineCareerChoices{};
         },
         [&](const assets::OnlineCareerChoices& choices) {
             auto own = current.empty() ? std::nullopt : profiles.settings(current);
             return own && assets::writeOnlineCareer(*own, choices) && profiles.writeSettings(current, *own);
         }});
    // The driver in use from the last run: their options as their profile
    // has them now (the game may have changed them since).
    if (const auto own = current.empty() ? std::nullopt : profiles.settings(current);
        own && game::applyGameSettings(*own, options)) {
        frontEnd.optionsChanged();
        engstrom::saveOptions(settingsDir, options);
    }
    // The driver's own controls: their profile's engstrom.dat.
    playerControls.setProfile({
        [&] { return !current.empty() && profiles.exists(current); },
        [&]() -> std::optional<std::vector<uint8_t>> {
            const auto own = profiles.readOwn(current);
            if (!own) return std::nullopt;
            const auto it = own->find("Controls");
            return it == own->end() ? std::nullopt : std::optional<std::vector<uint8_t>>(it->second);
        },
        [&](const std::vector<uint8_t>& section) { return profiles.writeOwn(current, "Controls", section); },
    });
    const std::string secondSection = play::PlayerControls::profileSection(1);
    secondControls.setProfile({
        [&] { return !current.empty() && profiles.exists(current); },
        [&, secondSection]() -> std::optional<std::vector<uint8_t>> {
            const auto own = profiles.readOwn(current);
            if (!own) return std::nullopt;
            const auto it = own->find(secondSection);
            return it == own->end() ? std::nullopt : std::optional<std::vector<uint8_t>>(it->second);
        },
        [&, secondSection](const std::vector<uint8_t>& section) {
            return profiles.writeOwn(current, secondSection, section);
        },
    });
    ui = input::Actions(playerControls.load(files), "UI");
    // The arcade's progress, after each arcade race, into the profile in
    // use (its Engstrom copy).
    frontEnd.setRecordsPath([&] { return profiles.recordsPath(); });
    frontEnd.setSaveProgress(
        [&](const assets::ArcadeSave& save) { return !current.empty() && profiles.writeArcade(current, save); });
    // The career of the profile in use: read as CAREER is chosen, saved into
    // its Engstrom copy.
    engstrom::CareerScreens::Profile career;
    career.read = [&]() -> std::optional<std::vector<uint8_t>> {
        if (current.empty()) return std::nullopt;
        return profiles.readCareer(current);
    };
    career.write = [&](const std::vector<uint8_t>& section) {
        return !current.empty() && profiles.writeCareer(current, section);
    };
    career.readAdded = [&] {
        game::career::AddedCarsSave added;
        if (current.empty()) return added;
        if (const auto sections = profiles.read(current)) {
            if (const auto it = sections->find(game::career::kToolCarsEntry); it != sections->end())
                added.toolEntry = it->second;
            if (const auto it = sections->find(game::career::kGearboxEntry); it != sections->end())
                added.gearboxes = it->second;
        }
        if (const auto own = profiles.readOwn(current)) {
            if (const auto it = own->find(game::career::kAddedCarsSection); it != own->end()) added.own = it->second;
        }
        return added;
    };
    career.writeAdded = [&](const game::career::AddedCarsSave& added) {
        if (current.empty()) return false;
        bool ok = !added.own || profiles.writeOwn(current, game::career::kAddedCarsSection, *added.own);
        if (added.toolEntry)
            ok = profiles.writeToolSection(current, game::career::kToolCarsEntry, *added.toolEntry) && ok;
        if (added.gearboxes)
            ok = profiles.writeToolSection(current, game::career::kGearboxEntry, *added.gearboxes) && ok;
        return ok;
    };
    career.name = [&] { return current.empty() ? std::string("Player") : current; };
    career.crew = [&] {
        const engstrom::ProfileStore::Crew crew = profiles.crew(current);
        return game::career::PlayerCrew{crew.name, crew.logo};
    };
    career.readScheme = [&]() -> std::optional<std::vector<uint8_t>> {
        if (current.empty()) return std::nullopt;
        return profiles.crewScheme(current);
    };
    career.writeScheme = [&](const std::vector<uint8_t>& scheme) {
        return !current.empty() && profiles.writeCrewScheme(current, scheme);
    };
    frontEnd.setCareerProfile(std::move(career));
    // The soundtrack, made once: its playlist carries on from race to race.
    play::MusicPlayer music(settings.gameDir);
    music.setPlaylist(options.soundtracksOff);
    frontEnd.setMusicPlayer(&music);

    // The front end steps at 1/60 s, as the game's frame; drawing follows the screen.
    constexpr float kStep = 1.0f / 60.0f;
    constexpr float kSideGlow = 0.45f;  // the menus' side bars: the glow's brightness (gfx::FrameParams::sideGlow)
    // The scripted keys' and shots' clock: from the first run's front end
    // being ready, on through the runs after it.
    const bool reloaded = session.started;  // a run after the MODS screen's
    if (!reloaded) session.start = std::chrono::steady_clock::now();
    session.started = true;
    const auto start = session.start;
    auto previous = std::chrono::steady_clock::now();
    float pending = 0.0f;
    bool wasDown = false;
    // Presses wait for the next step, so none is lost on a frame without one.
    frontend::UiKeys latched;
    bool latchedPress = false;
    frontend::UiInput uiInput;
    play::UiKeyReader keyReader;
    input::Gestures gestures;  // a phone's taps and swipes on the menus
    float nextShot = 0.0f;
    int shotCount = 0;
    if (!args.shots.empty()) std::filesystem::create_directories(args.shots);
    const auto shoot = [&](float t, bool now = false) {
        if (args.shots.empty() || (t < nextShot && !now)) return;
        gfx::Image image = device->captureFrame();
        for (size_t p = 3; p < image.rgba.size(); p += 4) image.rgba[p] = 255;  // as the window shows it
        char name[32];
        std::snprintf(name, sizeof name, "/shot_%04d.png", shotCount++);
        core::writePng(args.shots + name, image.width, image.height, image.rgba);
        if (!now) nextShot += 0.5f;
    };
    // F12: a screenshot in screenshots/ next to the executable, named by the time.
    const std::filesystem::path screenshots = std::filesystem::path(programFolder) / "screenshots";
    const auto screenshot = [&](bool wanted) {
        if (!wanted) return;
        gfx::Image image = device->captureFrame();
        for (size_t p = 3; p < image.rgba.size(); p += 4) image.rgba[p] = 255;
        std::filesystem::create_directories(screenshots);
        const std::time_t now = std::time(nullptr);
        char name[64];
        std::strftime(name, sizeof name, "engstrom_%Y%m%d_%H%M%S", std::localtime(&now));
        std::filesystem::path path = screenshots / (std::string(name) + ".png");
        for (int n = 2; std::filesystem::exists(path); ++n) {
            path = screenshots / (std::string(name) + "_" + std::to_string(n) + ".png");
        }
        core::writePng(path.string(), image.width, image.height, image.rgba);
        core::logInfo("screenshot: " + path.string());
    };
    std::unique_ptr<play::TrackSession> race;  // the race being run, if any
    // (Diagnostics) what the device holds around each race: the counts
    // before one race and the next should match (nothing a race made kept).
    const auto logHolding = [&device](const char* when) {
        if (core::diagnosticsOn())
            core::logDiagnostic(std::string("gfx: holding ") + when + ": " + gfx::describe(device->holding()));
    };
    std::array<bool, size_t(platform::Key::Count)> typedDown{};  // the keys down last frame (typing)
    [[maybe_unused]] bool finishKeyDown = false;                 // (testing) F8 last frame
    [[maybe_unused]] bool probeKeysDown = false;                 // (testing) F9 / SELECT + L last frame
    [[maybe_unused]] int probe = 0;                              // (testing) the device's render probe
    platform::InputState input;
    if (reloaded) {
        // The press that left the MODS screen counts no more: keys and
        // buttons still down are taken as held since before.
        ui.update(window->devices(), 0.0);
        keyReader.read(ui);
        wasDown = anyDown(window->devices());
        for (size_t i = 0; i < typedDown.size() && i < window->devices().keys.size(); ++i)
            typedDown[i] = window->devices().keys[i];
    }
    // (Testing) the scripted keys, fed in before each frame's events.
    bool scriptShot = false, scriptQuit = false;
#if ENGSTROM_DEV_TOOLS
    engstrom::KeyScript& keyScript = *session.keyScript;
#endif
    const auto takeScriptShot = [&](float t) {
        if (!scriptShot) return;
        scriptShot = false;
        if (args.shots.empty()) {
            screenshot(true);
        } else {
            shoot(t, true);
        }
    };
    engstrom::MenuStats menuStats;
    // The attract demo (docs/formats/replays.md, "The attract demo"): after
    // 100 s on the title screen with no input, attract1, the next time
    // attract2, and so on.
    float attractIdle = 0.0f;
    int attractNext = 1;
    std::unique_ptr<play::AttractRace> attract;
    const auto anyInput = [](const platform::Devices& d) {
        if (std::any_of(d.keys.begin(), d.keys.end(), [](bool k) { return k; })) return true;
        for (const platform::Gamepad& g : d.gamepads) {
            if (std::any_of(g.buttons.begin(), g.buttons.end(), [](bool b) { return b; })) return true;
            if (std::any_of(g.axes.begin(), g.axes.end(), [](float a) { return std::fabs(a) > 0.5f; })) return true;
        }
        return false;
    };
    while (!frontEnd.quit() && !frontEnd.modsChanged()) {
        core::flushLogIfDue();  // (lines waiting 2 s: never a write a frame)
        if (scriptQuit) break;  // (a frame after: a shot just asked for is taken)
        menuStats.begin();      // (a race's frames are timed by the race: play::FrameStats)
#if ENGSTROM_DEV_TOOLS
        const engstrom::KeyScript::Due due =
            keyScript.update(std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(), *window,
                             race ? std::string("race") : frontEnd.screen(), !race && frontEnd.messageUp());
        scriptQuit = due.quit;
        scriptShot = scriptShot || due.shot;
        if (!due.command.empty()) frontEnd.scriptCommand(due.command);
        for (const char c : due.typed) frontEnd.type(c);
#endif
        window->pollEvents(input);
        promptTracker.update(window->devices());
        frontEnd.setPromptPad(promptDevice().pad);
        // The pad in use gone (fewer pads, the prompts a pad's): a race
        // pauses, the menus ask for it back.
        const size_t pads = window->devices().gamepads.size();
        if (promptTracker.device().pad && pads < padsBefore && window->timeSeconds() - arrangedAt > 2.0) {
            if (race) {
                race->requestPause();
            } else {
                frontEnd.controllerLost();
            }
            core::logInfo("input: a pad was disconnected");
        }
        padsBefore = pads;
        if (input.quitRequested) break;
        auto now = std::chrono::steady_clock::now();
        const float elapsed = std::chrono::duration<float>(now - previous).count();
        float seconds = std::min(0.1f, elapsed);
        previous = now;
        // The LAN game's network, every frame on the real clock (its clocks
        // follow the host's): its events to the race (its notices) and the
        // front end.
        frontEnd.onlineUpdate(elapsed);
        if (engstrom::LanGame* lan = frontEnd.lanGame()) {
            lan->update(elapsed);
            const std::vector<net::lan::SessionEvent> events = lan->takeEvents();
            if (!events.empty()) {
                if (race) race->lanEvents(events);
                frontEnd.lanEvents(events);
            }
        }

        if (!race && frontEnd.screen() == "start" && !frontEnd.messageUp()) {
            attractIdle = anyInput(window->devices()) ? 0.0f : attractIdle + seconds;
            if (attractIdle >= args.attractIdle) {
                attractIdle = 0.0f;
                attract = play::loadAttractRace(settings.gameDir, attractNext);
                attractNext = attractNext == 1 ? 2 : 1;
                play::TrackSession::Config c;
                if (attract && play::arcadeRaceConfig(settings.gameDir, attract->spec, 0, c)) {
                    c.entries = &attract->entries;
                    c.looks = &attract->looks;
                    c.spectated = 0;
                    c.attract = &attract->file;
                    c.screen = settings;
                    c.widescreen = settings.widescreen;
                    c.options = &options;
                    c.playerControls = &playerControls;
                    c.intro = false;
                    c.settingsFolder = settingsDir;
                    c.exposure = args.exposure;
                    c.uiSound = [&frontEnd](const std::string& name) { frontEnd.playSound(name); };
                    frontEnd.stopMusic();
                    frontEnd.releaseForRace();
                    race = std::make_unique<play::TrackSession>(*device, *window, c);
                    previous = now = std::chrono::steady_clock::now();
                    seconds = 0.0f;
                } else {
                    attract.reset();
                }
            }
        } else if (!race) {
            attractIdle = 0.0f;
        }
        // A race the front end asks for: loaded behind its loading screen,
        // then run until its results are left.
        if (!race && frontEnd.raceWanted()) {
            shoot(0.0f, true);  // (the loading screen, as it stays during the load)
            const game::RaceSpec& wanted = *frontEnd.raceWanted();
            makePromptPictures();
            play::TrackSession::Config c;
            if (play::arcadeRaceConfig(settings.gameDir, wanted, wanted.number, c)) {
                c.entries = frontEnd.raceEntries();  // a career race's grid (a LAN race's)
                // The LAN game's race: its session drives the other machines' cars.
                if (net::lan::LanSession* session = frontEnd.lanRaceSession()) {
                    c.lan = session;
                    c.lanCars = frontEnd.lanRaceCars();
                    c.carsCollide = frontEnd.lanCarsCollide();
                }
                // Split screen: the two players on the devices split_selcar gave them.
                if (const auto seats = frontEnd.raceSeats()) {
                    c.seat = seats->first;
                    c.secondPlayer.emplace();
                    c.secondPlayer->seat = seats->second;
                    c.secondPlayer->autoGears = options.secondAutoGears;
                    c.secondPlayer->rumble = options.secondForceFeedback;
                    c.secondPlayer->playerControls = &secondControls;  // their own, and their pause's CONTROLS
                }
                c.looks = frontEnd.raceLooks();
                c.spectated = frontEnd.raceSpectated();
                c.respect = frontEnd.raceRespect();
                c.career = frontEnd.careerRaceRunning();
                c.bodyDamage = frontEnd.raceBodyDamage();
                c.screen = settings;
                c.widescreen = settings.widescreen;
                // The options: the race takes them, and the pause's OPTIONS changes them.
                c.options = &options;
                c.playerControls = &playerControls;
                c.optionsChanged = [&frontEnd] { frontEnd.optionsChanged(); };
                c.saveOptions = saveOptions;
                // A key prompt's UI action, for a tap on the pause's prompts.
                c.promptAction = [&](const std::string& texture) { return promptPictures->action(texture); };
                // The lap records: shown from Engstrom's copy (else the game's
                // file), a new one written to the copy, held by the profile.
                c.screen.records = profiles.recordsPath();
                c.screen.crewName = profiles.crew(current).name;           // the results' TEAM
                c.money = [](int v) { return engstrom::careerMoney(v); };  // the name tags' stakes
                c.submitRecord = [&](const std::string& world, const std::string& car, float score) {
                    profiles.submitRecord(world, car, score, current);
                };
                if (frontEnd.online().loggedIn()) {
                    c.reportOnline = [&](const play::TrackSession::Config::OnlineResult& r) {
                        if (r.score > 0)
                            frontEnd.online().reportShowOff(r.world, r.car, r.score);
                        else
                            frontEnd.online().reportLap(r.world, r.car, r.bhp, r.bestLap, r.topSpeed);
                    };
                }
                c.autopilot = args.autopilot;
                c.intro = args.intro;
                c.pauseMenu = true;
                c.music = &music;
                c.settingsFolder = settingsDir;
                c.exposure = args.exposure;
                c.showMirror = args.showMirror;
                c.passesWhenPaused = args.passesWhenPaused;
                c.uiSound = [&frontEnd](const std::string& name) { frontEnd.playSound(name); };
                if (const std::string note = frontEnd.messageText("not_yet"); !note.empty()) c.notYet = note;
                frontEnd.stopMusic();
                frontEnd.releaseForRace();
                logHolding("before the race");
                race = std::make_unique<play::TrackSession>(*device, *window, c);
                logHolding("in the race");
            } else {
                frontEnd.raceEnded({});
            }
            previous = now = std::chrono::steady_clock::now();
            seconds = 0.0f;
        }
        if (race) {
#if ENGSTROM_DEV_TOOLS
            // (Testing) F8: the race finishes now, every car at its pace so far.
            const bool f8 = window->devices().keys[size_t(platform::Key::F8)];
            if (f8 && !finishKeyDown) race->finishNow();
            finishKeyDown = f8;
            // (Testing) F9, or a pad's SELECT + L: the device's next render probe.
            bool probeKeys = window->devices().keys[size_t(platform::Key::F9)];
            for (const platform::Gamepad& g : window->devices().gamepads)
                probeKeys = probeKeys || (g.buttons[size_t(platform::GamepadButton::Back)] &&
                                          g.buttons[size_t(platform::GamepadButton::LeftShoulder)]);
            if (probeKeys && !probeKeysDown && device->setProbe(probe + 1)) ++probe;
            probeKeysDown = probeKeys;
#endif
            const play::TrackSession::Event event = race->update(seconds);
            if (event == play::TrackSession::Event::Leave && attract) {
                // The attract demo over: back to the title screen.
                race.reset();
                attract.reset();
                frontEnd.attractEnded();
                // The press that ended it counts no more (the game resets its input).
                ui.update(window->devices(), 0.0);
                keyReader.read(ui);
                wasDown = anyDown(window->devices());

                continue;
            }
            if (event == play::TrackSession::Event::Leave) {
                std::vector<game::ArcadeProgress::Result> results;
                for (const play::TrackSession::Outcome& o : race->finishes()) {
                    results.push_back({o.finished, o.place, o.sprintStanding, o.showOffScore, o.challengeFailed});
                }
                if (frontEnd.careerRaceRunning()) {
                    std::vector<game::career::DriverFinish> finishes;
                    for (const play::TrackSession::CarFinish& f : race->carFinishes())
                        finishes.push_back({f.finished,
                                            f.time,
                                            -1,
                                            {f.dents, f.steering, f.turbo, f.leak, f.neonDamaged, f.neonGone},
                                            f.tyreWear,
                                            f.brakeWear,
                                            f.nitroTank});
                    const play::TrackSession::Outcome o = race->outcome();
                    frontEnd.careerRaceEnded(finishes, race->crewContacts(), o.showOffScore, !o.challengeFailed,
                                             race->standingsBeforeFinish(), race->standingsBeforeFinishTime());
                } else if (frontEnd.testDriveRunning() && !race->carFinishes().empty()) {
                    const play::TrackSession::CarFinish f = race->carFinishes().front();
                    frontEnd.testDriveEnded(f.tyreWear, f.brakeWear, f.nitroTank);
                }
                race.reset();
                logHolding("after the race");
                menuStats.reset();
                music.stop();  // leaving the race stops the soundtrack (the menu loop comes back)
                frontEnd.raceEnded(results);
                continue;
            }
            const float t = std::chrono::duration<float>(now - start).count();
            race->draw({core::Mat4::identity(), {}, 0.0f}, seconds, t, true);
            shoot(t);
            screenshot(input.keyScreenshot);
            takeScriptShot(t);
            continue;
        }

        ui.update(window->devices(), seconds);
        typeKeys(window->devices(), typedDown, frontEnd);
        const bool down = anyDown(window->devices());
        const bool pressed = down && !wasDown;
        wasDown = down;
        // A finger on the screen holds as a key does (the Juice Games logo
        // skips while one is held); its press is its tap, below.
        const bool held = down || !window->devices().pointers.empty();
        frontend::UiKeys keys = keyReader.read(ui);
        // Touch (docs/port/touch.md): a tap on a row or a key prompt does
        // what the keys would, and counts as a key pressed; a swipe is a
        // direction. The menus are drawn in the centred layout area.
        {
            const float sw = float(settings.windowWidth), sh = float(settings.windowHeight);
            const float left = (sw - settings.layoutWidth()) * 0.5f;
            const auto action = [&](const std::string& texture) { return promptPictures->action(texture); };
            for (const input::Gesture& g :
                 gestures.update(window->devices().pointerEvents, window->timeSeconds(), sw / std::max(sh, 1.0f))) {
                if (g.kind == input::Gesture::Kind::Tap) {
                    const frontend::UiKeys t = frontEnd.tap(g.x * sw - left, g.y * sh, action, 0.09f * sh);
                    latched.left = latched.left || t.left;
                    latched.right = latched.right || t.right;
                    latched.start = latched.start || t.start;
                    latched.select = latched.select || t.select;
                    latched.back = latched.back || t.back;
                    for (size_t i = 0; i < t.extra.size(); ++i) latched.extra[i] = latched.extra[i] || t.extra[i];
                    latchedPress = true;
                } else {
                    latched.left = latched.left || g.dx < 0;
                    latched.right = latched.right || g.dx > 0;
                    latched.up = latched.up || g.dy < 0;
                    latched.down = latched.down || g.dy > 0;
                }
            }
        }
        // The right stick turns the menus' car views (the dealer's, the
        // workshop's).
        play::ShowroomView::setStick(ui.value("AXIS2_X"), ui.value("AXIS2_Y"));
        latched.left = latched.left || keys.left;
        latched.right = latched.right || keys.right;
        latched.up = latched.up || keys.up;
        latched.down = latched.down || keys.down;
        latched.start = latched.start || keys.start;
        latched.select = latched.select || keys.select;
        latched.back = latched.back || keys.back;
        for (size_t i = 0; i < keys.extra.size(); ++i) latched.extra[i] = latched.extra[i] || keys.extra[i];
        latchedPress = latchedPress || pressed;
        menuStats.lap(engstrom::MenuStats::Part::Input);
        pending += seconds;
        int steps = 0;
        while (pending >= kStep) {
            ++steps;
            const frontend::UiKeys stepKeys = latched;
            frontEnd.step(uiInput.step(stepKeys, kStep), keys, latchedPress, held, kStep);
            // Taps are used up; held directions carry on into the next step.
            latched = {};
            latched.left = keys.left, latched.right = keys.right, latched.up = keys.up, latched.down = keys.down;
            latchedPress = false;
            pending -= kStep;
        }
        menuStats.lap(engstrom::MenuStats::Part::Steps);

        gfx::FrameParams frame;
        frame.clearColour[0] = frame.clearColour[1] = frame.clearColour[2] = 0.0f;  // behind the windows: black
        // A screen wider than the layout area: its side bars glow with the menu's colours.
        frame.sideGlow = options.sideGlow ? kSideGlow : 0.0f;
        if (device->beginFrame(frame)) {
            const float t = std::chrono::duration<float>(now - start).count();
            frontEnd.draw(*device, settings.layoutWidth(), float(args.height), t, seconds);
            device->setBrightness(options.brightness);  // live, as the GRAPHICS page moves it
            device->setMultisample(options.antialiasing);
            device->endFrame();
            menuStats.lap(engstrom::MenuStats::Part::Draw);
            menuStats.frame(steps, device->takeCost());
            shoot(t);
            screenshot(input.keyScreenshot);
            takeScriptShot(t);
        }
    }
    return frontEnd.modsChanged() ? SessionEnd::ModsChanged : SessionEnd::Quit;
}

#ifdef __PROSPERO__
// Hand the bundled graft helper (/app0/engstrom-graft.elf) to the console's
// ELF loader on 127.0.0.1:9021, the way prospero-deploy does: stream the raw
// ELF over a TCP connection and close. The loader runs it, and it grafts
// /data/engstrom into this app's sandbox (docs/port/ps5.md, "Reading the game
// files"). Best effort: if the loader is not listening we just log it and the
// "files not found" screen follows as before.
void pushGraftPayload(const std::string& programFolder) {
    const std::string path = programFolder + "/engstrom-graft.elf";
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        core::logInfo("graft: no helper at " + path);
        return;
    }
    const std::vector<char> elf((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (elf.empty()) {
        core::logInfo("graft: the helper is empty");
        return;
    }

    const int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        core::logInfo("graft: socket() failed");
        return;
    }
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(9021);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(sock, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0) {
        core::logInfo("graft: the ELF loader is not listening on 127.0.0.1:9021");
        close(sock);
        return;
    }
    size_t sent = 0;
    while (sent < elf.size()) {
        const ssize_t n = send(sock, elf.data() + sent, elf.size() - sent, 0);
        if (n <= 0) break;
        sent += static_cast<size_t>(n);
    }
    shutdown(sock, SHUT_WR); // the loader runs the ELF once it reads EOF
    close(sock);
    core::logInfo("graft: sent the helper to the ELF loader (" + std::to_string(sent) + " bytes)");
}
#endif

// The game folder, found as resolveGameFolder finds it. On PS5 the folder
// (/data/engstrom) is grafted into the app's sandbox by the graft helper,
// which the app hands to the ELF loader itself (docs/port/ps5.md, "Reading
// the game files"); the graft lands a moment after that, so there the search
// is retried for a short while before the "files not found" screen is shown.
// A folder given on the command line, or the no-game test, is not retried.
std::string resolveGameFolderOnPlatform(const std::string& given, const std::string& programFolder,
                                        bool searchNothing) {
#ifdef __PROSPERO__
    if (given.empty() && !searchNothing) {
        // A folder install (ShadowMountPlus already grafts /data) finds the
        // files at once; only a packaged title, whose sandbox hides /data,
        // needs the graft helper, so push it only when the files are missing.
        try {
            return play::resolveGameFolder(given, programFolder, searchNothing);
        } catch (const play::ProblemError&) {
            core::logInfo("the game files are not in place; handing the graft helper to the ELF loader");
        }
        pushGraftPayload(programFolder);
        constexpr auto kWaitFor = std::chrono::seconds(15);
        const auto start = std::chrono::steady_clock::now();
        for (;;) {
            try {
                return play::resolveGameFolder(given, programFolder, searchNothing);
            } catch (const play::ProblemError&) {
                if (std::chrono::steady_clock::now() - start >= kWaitFor) throw;
                std::this_thread::sleep_for(std::chrono::milliseconds(300));
            }
        }
    }
#endif
    return play::resolveGameFolder(given, programFolder, searchNothing);
}

int run(int argc, char** argv) {
    Args args;
    if (!parseArgs(argc, argv, args)) {
        std::fprintf(stderr,
                     "usage: engstrom [--game DIR] [--window WxH] [--no-exposure] [--settings DIR]\n"
#if ENGSTROM_DEV_TOOLS
                     "testing: [--first WINDOW] [--shots DIR] [--autopilot] [--no-intro] [--mute] [--ui-anchored] "
                     "[--ui-scaled-text] "
                     "[--pad-prompts LAYOUT] [--keys SCRIPT] [--diagnostics] [--show-mirror] "
                     "[--lan-ports SEARCH,GAME,SEARCHTO] [--lan-fail-sends SECONDS] [--online-servers IP]\n"
#endif
        );
        return 2;
    }
    audio::muted() = args.mute;
    // The user's folder: --settings's, else platform::settingsFolder's choice.
    if (!args.settings.empty()) platform::useSettingsFolder(args.settings);
    // The log in it too (the only one a console shows), before anything can fail.
    if (!platform::settingsFolder().empty()) core::setLogFile(platform::settingsFolder() + "engstrom.log");
    // The log's diagnostics: --diagnostics (testing), or the user folder's
    // dev.toml (readDevFile).
    readDevFile(platform::settingsFolder(), args);
    if (core::kLogsBuilt) core::setDiagnostics(args.diagnostics);
    // The program's own folder (config/, data/ beside it): the system's word
    // for it, else argv[0]'s (a console title may be started with no argv[0]).
    std::string programFolder = platform::executableFolder();
    if (programFolder.empty() && argc > 0 && argv[0]) {
        programFolder = core::absolutePath(std::filesystem::path(argv[0])).parent_path().string();
    }
    core::logInfo("Engstrom " ENGSTROM_VERSION " starting: program folder " + programFolder + ", " +
                  std::to_string(argc) + " argument(s)");
    play::ScreenSettings settings;
    settings.uiAnchored = args.uiAnchored;
    settings.uiScaledText = args.uiScaledText;
#if ENGSTROM_DEV_TOOLS
    // (Testing) ENGSTROM_NO_GAME_SEARCH: as if no place held the game (the
    // error screen's list of places).
    const bool searchNothing = std::getenv("ENGSTROM_NO_GAME_SEARCH") != nullptr;
#else
    const bool searchNothing = false;
#endif
    settings.gameDir = resolveGameFolderOnPlatform(args.game, programFolder, searchNothing);
    // The port's files and the mods (the user folder's mods/).
    useMods(programFolder, platform::settingsFolder());

    // The user's folder: options, controls, profile copies.
    const std::string settingsDir = platform::settingsFolder();
    core::logInfo("user folder: " + settingsDir);
    // The player's options (settings.toml in the settings folder).
    bool freshOptions = false;
    game::Options options = engstrom::loadOptions(settingsDir, &freshOptions);
    // The window: --window's size (a window), else the options' display.
    const bool fullscreen = !args.windowGiven && options.fullscreen;
    if (!args.windowGiven && options.windowWidth > 0 && options.windowHeight > 0) {
        args.width = options.windowWidth;
        args.height = options.windowHeight;
    }
    auto window = platform::createWindow("Engstrom", args.width, args.height, fullscreen);
    // Its icon: Engstrom's own (docs/branding/icon.png, copied to data/).
    if (const auto png =
            core::GameFiles::readFile((std::filesystem::path(core::layers().portDir) / "data" / "icon.png").string())) {
        uint32_t w = 0, h = 0;
        std::vector<uint8_t> rgba;
        if (core::readPng(*png, w, h, rgba)) window->setIcon(int(w), int(h), rgba.data());
    }
    if (fullscreen) {
        // Drawn at the screen's own size.
        int w = 0, h = 0;
        window->pixelSize(w, h);
        if (w > 0 && h > 0) args.width = w, args.height = h;
    }
    settings.windowWidth = args.width;
    settings.windowHeight = args.height;
    settings.widescreen = options.widescreen;
    // The game was made for 4:3 and 16:9: a wider screen (a phone's, an
    // ultrawide monitor) shows its menus and HUD at 16:9 in the middle, its
    // races widened to the edges.
    settings.layoutAspect = 16.0f / 9.0f;
    auto device = gfx::createDevice(*window);
    device->setAreaAspect(settings.layoutAspect);
    // The front end, run again from the main menu each time the MODS screen
    // changes the mods: the window and the device kept, everything read
    // from files read again (docs/port/modding.md, "The MODS screen").
    Session session{args, settings, *window, *device, programFolder, settingsDir, options, freshOptions};
#if ENGSTROM_DEV_TOOLS
    engstrom::KeyScript keyScript(args.keys);
    session.keyScript = &keyScript;
#endif
    for (;;) {
        SessionEnd end = SessionEnd::Quit;
        bool withMods = true;
        try {
            end = runSession(session);
        } catch (const std::exception& e) {
            // With mods, a failure may be theirs: the game again without
            // them, saying why (from where it was going: the intro at
            // startup, else the main menu). Without, it is the game's.
            if (core::layers().mods.empty()) throw;
            core::logError(std::string("mods: the game failed with them (") + e.what() + "); it runs without");
            session.modsProblem = e.what();
            withMods = false;
            end = SessionEnd::ModsChanged;
        }
        if (end != SessionEnd::ModsChanged) break;
        // Black while the game is read again.
        gfx::FrameParams black;
        if (device->beginFrame(black)) device->endFrame();
        useMods(programFolder, withMods ? settingsDir : std::string());
        session.freshOptions = false;
        if (session.started) args.first = "menu";
    }
    return 0;
}

} // namespace

namespace {

// Whatever stopped Engstrom, told on screen in a window of its own
// (play::showProblem) and in the log: how the screen ended.
play::ProblemEnd showStopped(int argc, char** argv, const play::Problem& problem) {
    Args args;
    parseArgs(argc, argv, args);
    play::ErrorScreenOptions screen;
    if (args.windowGiven) screen.width = args.width, screen.height = args.height;
    // The player's language first (the GAME page's LANGUAGE, if the options
    // can be read), then the system's.
    try {
        const std::string language = engstrom::loadOptions(platform::settingsFolder()).language;
        if (!language.empty()) screen.preferred.push_back(language);
    } catch (const std::exception&) {
    }
    for (const std::string& l : platform::preferredLanguages()) screen.preferred.push_back(l);
#if ENGSTROM_DEV_TOOLS
    if (!args.shots.empty()) {
        std::error_code ec;
        std::filesystem::create_directories(args.shots, ec);
        screen.shots = args.shots;
    }
#endif
    screen.chooseFolder = problem.chooseFolder && platform::canPickGameFolder();
    const play::ProblemEnd end = play::showProblem(problem, screen);
    core::flushLog();  // (on Android the process outlives main: nothing flushes at exit)
    return end;
}

} // namespace

int main(int argc, char** argv) {
    // Again from the start when the error screen's folder picker gave a
    // folder (Android): the search then finds it.
    for (;;) {
        play::ProblemEnd end;
        try {
            const int code = run(argc, argv);
            core::flushLog();
            return code;
        } catch (const play::ProblemError& e) {
            end = showStopped(argc, argv, e.problem());
        } catch (const std::exception& e) {
            end = showStopped(argc, argv, play::problemFrom(e));
        }
        if (end != play::ProblemEnd::FolderChosen) return 1;
        core::logInfo("starting again with the folder chosen");
    }
}
