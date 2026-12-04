// inputcheck: shows what the action layer reads from your keyboard,
// gamepads, wheels and pedals, using the game's own controls files.
//
//   inputcheck <juiced-folder> [map] [--player n] [--controls file] [--rumble] [--seconds n] [--list]
//
// [map] is an action map from the controls files: DRIVER1 (default), UI,
// DEBUG. Keep the small window focused for keyboard input. Prints the
// devices found, then each action whose value changes; Esc or closing the
// window quits. --player 2 reads the second player's devices (the second
// gamepad); --controls applies your own bindings file (TOML, or the
// game's syntax; docs/formats/controls.md); --rumble shakes the player's
// gamepad when it connects; --ffb plays a test pattern on a force-feedback
// wheel (spring, push left and right, vibration); --seconds quits after n
// seconds; --list prints the map's bindings (the game's with the file's
// over them), one a line, and quits. Without --controls, controls.toml in
// the settings folder is used if it exists (the folder is printed at start).

#include "core/game_files.h"
#include "core/log.h"
#include "input/actions.h"
#include "platform/platform.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace {

// Two seconds each: centring spring, a push alternating left and right, a
// road-like vibration; repeated.
void testForceFeedback(platform::Window& window, double now, int& phase) {
    platform::ForceFeedback* ffb = window.forceFeedback();
    if (!ffb) return;
    const int current = int(now / 2.0) % 3;
    if (current != phase) {
        ffb->stopAll();
        static const char* const kNames[] = {"spring", "push left / right", "vibration"};
        std::printf("force feedback on '%s': %s\n", ffb->deviceName().c_str(), kNames[current]);
        phase = current;
    }
    if (current == 0) ffb->condition(0, platform::ForceFeedback::Condition::Spring, 0.6f, 1.0f);
    if (current == 1) ffb->constant(1, std::sin(float(now) * 3.0f) * 0.5f);
    if (current == 2) ffb->periodic(2, platform::ForceFeedback::Wave::Triangle, 0.3f, 40.0f);
}

} // namespace

int main(int argc, char** argv) {
    core::setDiagnostics(true);  // a developer tool: the log's diagnostics too
    std::string installDir, mapName = "DRIVER1", userControls;
    double seconds = -1.0;
    int player = 1;
    bool rumble = false, ffb = false, list = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--seconds" && i + 1 < argc) {
            seconds = std::atof(argv[++i]);
        } else if (a == "--player" && i + 1 < argc) {
            player = std::max(1, std::atoi(argv[++i]));
        } else if (a == "--controls" && i + 1 < argc) {
            userControls = argv[++i];
        } else if (a == "--rumble") {
            rumble = true;
        } else if (a == "--ffb") {
            ffb = true;
        } else if (a == "--list") {
            list = true;
        } else if (installDir.empty()) {
            installDir = a;
        } else {
            mapName = a;
        }
    }
    if (installDir.empty()) {
        std::fprintf(stderr,
                     "usage: inputcheck <juiced-folder> [DRIVER1|UI|DEBUG] [--player n] [--controls file]"
                     " [--rumble] [--ffb] [--seconds n] [--list]\n");
        return 2;
    }

    try {
        core::GameFiles files(installDir);
        files.mount("scripts.dat");
        auto window = platform::createWindow("Engstrom inputcheck (keep focused)", 480, 120);
        std::printf("settings folder: %s\n", window->settingsFolder().c_str());
        const input::Seat seat = input::Seat::player(player - 1);
        const std::string userFile = input::userControlsFile(userControls, window->settingsFolder());
        const std::vector<input::ActionMap> maps = input::loadControls(files, userFile);
        if (list) {
            for (const input::ActionMap& m : maps) {
                if (m.name != mapName) continue;
                for (const input::Binding& b : m.bindings) {
                    const std::string second = b.control2.valid() ? " / " + input::controlName(b.control2) : "";
                    std::printf("%-24s %s%s%s%s\n", b.action.c_str(), input::controlName(b.control).c_str(),
                                second.c_str(), b.sign < 0 ? " negative" : b.sign > 0 ? " positive" : "",
                                b.oneShot ? " one-shot" : "");
                }
            }
            return 0;
        }
        input::Actions actions(maps, mapName, seat);
        std::printf("%s, player %d: %zu bindings, %zu actions\n", mapName.c_str(), player, actions.bindingCount(),
                    actions.names().size());
        int ffbPhase = -1;
        platform::InputState viewerInput;
        std::map<std::string, float> shown;
        size_t gamepads = size_t(-1), joysticks = size_t(-1);
        double last = window->timeSeconds();
        for (;;) {
            window->pollEvents(viewerInput);
            if (viewerInput.quitRequested || viewerInput.keyEscape) break;
            const double now = window->timeSeconds();
            if (seconds >= 0.0 && now > seconds) break;
            const platform::Devices& devices = window->devices();
            if (devices.gamepads.size() != gamepads || devices.joysticks.size() != joysticks) {
                gamepads = devices.gamepads.size();
                joysticks = devices.joysticks.size();
                std::printf("devices: keyboard");
                for (const auto& g : devices.gamepads) std::printf(", gamepad '%s'", g.name.c_str());
                for (const auto& j : devices.joysticks) {
                    std::printf(", joystick '%s' (%zu axes, %zu buttons)", j.name.c_str(), j.axes.size(),
                                j.buttons.size());
                }
                std::printf("\n");
                if (rumble && seat.gamepad >= 0) window->rumble(size_t(seat.gamepad), 0.6f, 0.6f, 500);
            }
            if (ffb) testForceFeedback(*window, now, ffbPhase);
            actions.update(devices, now - last);
            last = now;
            for (const std::string& name : actions.names()) {
                const float v = actions.value(name);
                const bool fired = actions.active(name);
                float& old = shown[name];
                if (std::fabs(v - old) >= 0.05f || (v == 0.0f && old != 0.0f) || fired) {
                    std::printf("%-24s %+.2f%s\n", name.c_str(), v, fired ? "  (active)" : "");
                    old = v;
                }
            }
            std::fflush(stdout);
        }
    } catch (const std::exception& e) {
        core::logError(e.what());
        return 1;
    }
    return 0;
}
