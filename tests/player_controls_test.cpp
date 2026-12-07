// Where a player's controls are kept (play::PlayerControls): split screen's
// player 2's apart from player 1's, without a driver (settings.toml's
// [player-2] preset, controls-2.toml) and with one (their own section of
// player 1's engstrom.dat, player 1's section untouched).

#include "play/player_controls.h"
#include "core/layers.h"
#include "game/options/options.h"
#include "input/controls.h"
#include "input/controls_section.h"
#include "play/controls_preset.h"

#include <cstdio>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const std::string& what) {
    if (!ok) {
        ++failures;
        std::printf("FAIL: %s\n", what.c_str());
    }
}

} // namespace

int main() {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "engstrom_player_controls_test";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const std::string folder = dir.string() + "/";

    input::ControlsChoice custom;
    custom.preset = "custom";
    custom.hasCustom = true;
    input::ActionMap driver;
    driver.name = "DRIVER1";
    input::Binding throttle;
    throttle.action = "ACCELERATE";
    throttle.control = input::parseControl("KEY_W");
    driver.bindings.push_back(throttle);
    custom.custom.push_back(driver);

    {
        // No driver in use: the machine's, each player's own.
        game::Options options;
        play::PlayerControls first(folder, options), second(folder, options, 1);
        input::ControlsChoice modern;
        modern.preset = "modern";
        modern.brakeReverses = false;
        check(second.save(modern) && options.secondControlsPreset == "modern" && options.controlsPreset == "classic" &&
                  options.secondBrakeReverses == false && !options.brakeReverses,
              "player 2's preset kept apart from player 1's");
        check(second.choice().preset == "modern" && first.choice().preset == "classic",
              "each player reads their own preset");
        check(second.save(custom) && fs::exists(dir / "controls-2.toml") && !fs::exists(dir / "controls.toml"),
              "player 2's CUSTOM bindings in controls-2.toml, not player 1's controls.toml");
        const input::ControlsChoice back = second.choice();
        check(back.hasCustom && !back.custom.empty() && !first.choice().hasCustom,
              "player 2's CUSTOM bindings read back, player 1 has none");
    }
    {
        // A driver in use: player 1's profile, a section each.
        game::Options options;
        std::map<std::string, std::vector<uint8_t>> sections;
        const auto profile = [&](int seat) {
            const std::string name = play::PlayerControls::profileSection(seat);
            play::PlayerControls::Profile p;
            p.inUse = [] { return true; };
            p.read = [&sections, name]() -> std::optional<std::vector<uint8_t>> {
                const auto it = sections.find(name);
                return it == sections.end() ? std::nullopt : std::optional<std::vector<uint8_t>>(it->second);
            };
            p.write = [&sections, name](const std::vector<uint8_t>& data) {
                sections[name] = data;
                return true;
            };
            return p;
        };
        play::PlayerControls first(folder, options), second(folder, options, 1);
        first.setProfile(profile(0));
        second.setProfile(profile(1));
        input::ControlsChoice classic;
        classic.preset = "classic";
        check(first.save(classic), "player 1's controls saved");
        const std::vector<uint8_t> before = sections["Controls"];
        check(second.save(custom) && sections.count("Controls2") && sections["Controls"] == before,
              "player 2's in Controls2, player 1's Controls byte for byte as it was");
        check(second.choice().preset == "custom" && first.choice().preset == "classic" &&
                  options.secondControlsPreset == "classic",
              "each player's from their own section, the machine's untouched");
    }
    {
        // A lone Joy-Con held sideways: its own layout over the preset, the
        // other pads' left alone (config/controls-switch-joycon.toml).
        core::Layers layers;
        layers.portDir = fs::path(ENGSTROM_CONFIG_DIR).parent_path().string();
        core::setLayers(layers);
        const auto same = [](const input::Control& a, const char* name) {
            const input::Control b = input::parseControl(name);
            return a.kind == b.kind && a.index == b.index;
        };
        input::ActionMap driver;
        driver.name = "DRIVER1";
        input::Binding camera;
        camera.action = "CHANGE_CAMERA";
        camera.control = input::parseControl("GAMEPAD_Y");
        driver.bindings.push_back(camera);
        std::vector<input::ActionMap> maps{driver};
        platform::Devices d;
        d.gamepads.resize(2);
        d.gamepads[1].sideways = true;
        input::Seat pad0, pad1;
        pad1.gamepad = 1;
        std::vector<input::ActionMap> mine = maps;
        check(!play::applySidewaysLayout(mine, d, pad0) && mine[0].bindings.size() == 1,
              "a pad held normally keeps the preset");
        check(play::applySidewaysLayout(maps, d, pad1), "a lone Joy-Con takes its own layout");
        int gearUpOnY = 0, cameras = 0, startBindings = 0;
        for (const input::Binding& b : maps[0].bindings) {
            if (b.action == "GEAR_UP" && same(b.control, "GAMEPAD_Y")) ++gearUpOnY;
            if (b.action == "CHANGE_CAMERA") ++cameras;
            if (same(b.control, "GAMEPAD_START") && (b.hold > 0.0f || b.tap > 0.0f)) ++startBindings;
        }
        check(gearUpOnY == 1 && cameras == 0 && startBindings == 2,
              "its top button shifts up, no CHANGE VIEW, + / - tap and hold");
    }
    fs::remove_all(dir);
    if (failures == 0) std::printf("player controls: all passed\n");
    return failures ? 1 : 0;
}
