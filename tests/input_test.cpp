// Tests for the action layer (src/input) with simulated devices. No game
// files needed: the bindings are written here in the controls-file syntax.
//
//   ctest --test-dir build      (or run build/tests/input_test directly)

#include "core/text.h"
#include "input/actions.h"
#include "input/controls_section.h"
#include "input/prompt_device.h"
#include "input/split_seats.h"
#include "input/touch_gestures.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what);
        ++failures;
    }
}

bool near(float a, float b) {
    return std::fabs(a - b) < 1e-3f;
}

const char* kControls = R"(
; keyboard, as in controls_dx9_e.txt
[BeginActionMap]
Name DRIVER1
Device KEYBOARD_MOUSE
[BeginAction]
Name STEERING
Type ANALOGUE
Control KEY_LEFT
Control2 KEY_RIGHT
Attack 1.5
Decay 3.0
[EndAction]
[BeginAction]
Name GEAR_UP
Type DIGITAL
Control KEY_NEXT
OneShot
[EndAction]
[EndActionMap]

; DirectInput semantics are skipped
[BeginActionMap]
Name DRIVER1
Device ACTION_MAP
[BeginAction]
Name STEERING
Type ANALOGUE
Control "DIAXIS_DRIVINGR_STEER 'Steering'"
[EndAction]
[EndActionMap]

; a wheel, as the GAME_DEVICE sections
[BeginActionMap]
Name DRIVER1
Device GAME_DEVICE
[BeginAction]
Name STEERING
Type ANALOGUE
Control AXIS_X
Deadzone 0.1
[EndAction]
[EndActionMap]

; a gamepad, as in controls_xbox.txt
[BeginActionMap]
Name DRIVER1
[BeginAction]
Name THROTTLE
Type ANALOGUE
Control GAMEPAD_RIGHT_TRIGGER
[EndAction]
[BeginAction]
Name REAR_VIEW
Type DIGITAL
Control GAMEPAD_RIGHT_THUMB_Y
Sign NEGATIVE
[EndAction]
[EndActionMap]
)";

} // namespace

void testPromptDevice() {
    // The prompts follow the last device used.
    input::PromptDeviceTracker t;
    platform::Devices d;
    d.gamepads.resize(1);
    d.gamepads[0].family = platform::GamepadFamily::Shapes;
    check(!t.update(d) && !t.device().pad, "prompts: the keyboard at first, with one attached");
    d.gamepads[0].buttons[size_t(platform::GamepadButton::South)] = true;
    check(t.update(d) && t.device().pad && t.device().family == platform::GamepadFamily::Shapes,
          "prompts: a pad's button switches to that pad");
    check(!t.update(d), "prompts: a button held is no new press");
    d.keys[size_t(platform::Key::A)] = true;
    check(t.update(d) && !t.device().pad, "prompts: a key switches back to the keyboard");
    d.gamepads[0].buttons = {};
    d.gamepads[0].axes[size_t(platform::GamepadAxis::LeftX)] = 0.3f;
    check(!t.update(d) && !t.device().pad, "prompts: a stick inside half way changes nothing");
    d.gamepads[0].axes[size_t(platform::GamepadAxis::LeftX)] = -0.8f;
    check(t.update(d) && t.device().pad, "prompts: a stick past half way switches to the pad");

    input::PromptDeviceTracker console;
    platform::Devices noKeyboard;
    noKeyboard.keyboard = false;
    noKeyboard.gamepads.resize(1);
    console.update(noKeyboard);
    check(console.device().pad, "prompts: no keyboard, a pad there: the pad from the start");
}

// A driver's Controls section (engstrom.dat): written and read back whole.
void testControlsSection() {
    input::ControlsChoice c;
    c.preset = "custom";
    c.hasCustom = true;
    input::Binding steer;
    steer.action = "STEERING";
    steer.analogue = true;
    steer.control = input::parseControl("KEY_LEFT");
    steer.control2 = input::parseControl("KEY_RIGHT");
    steer.attack = 1.5f;
    steer.decay = 3.0f;
    input::Binding gas;
    gas.action = "THROTTLE";
    gas.analogue = true;
    gas.control = input::parseControl("GAMEPAD_RIGHT_TRIGGER");
    gas.sign = 1;
    gas.deadzone = 0.1f;
    gas.saturation = 0.9f;
    input::Binding wheel;
    wheel.action = "GEAR_UP";
    wheel.control = input::parseControl("BUTTON_5");
    wheel.oneShot = true;
    input::Binding axis;
    axis.action = "BRAKE";
    axis.analogue = true;
    axis.control = input::parseControl("AXIS_RZ");
    axis.sign = -1;
    c.custom = {{"DRIVER1", {steer, gas, wheel, axis}, {"HORN"}}, {"UI", {}, {}}};
    const std::vector<uint8_t> bytes = input::writeControlsSection(c);
    const auto back = input::parseControlsSection(bytes);
    bool same = back && back->preset == "custom" && back->hasCustom && back->custom.size() == 2 &&
                back->custom[0].name == "DRIVER1" && back->custom[0].bindings.size() == 4 &&
                back->custom[0].cleared == std::vector<std::string>{"HORN"} && back->custom[1].name == "UI";
    for (size_t i = 0; same && i < 4; ++i) {
        const input::Binding& a = c.custom[0].bindings[i];
        const input::Binding& b = back->custom[0].bindings[i];
        same = a.action == b.action && a.analogue == b.analogue && a.control.kind == b.control.kind &&
               a.control.index == b.control.index && a.control2.kind == b.control2.kind &&
               a.control2.index == b.control2.index && a.sign == b.sign && a.deadzone == b.deadzone &&
               a.saturation == b.saturation && a.oneShot == b.oneShot && a.attack == b.attack && a.decay == b.decay;
    }
    check(same && c.custom[0].bindings[0].control.valid() && c.custom[0].bindings[2].control.valid() &&
              c.custom[0].bindings[3].control.valid(),
          "Controls section: keys, a trigger, a wheel button and axis, the unbound kept");
    check(back && !back->brakeReverses, "Controls section: HOLD BRAKE TO REVERSE unset, the preset's");
    c.brakeReverses = false;
    const auto set = input::parseControlsSection(input::writeControlsSection(c));
    // A version 1 section: no reverse byte at its end.
    std::vector<uint8_t> first(bytes.begin(), bytes.end() - 1);
    first[0] = 1;
    const auto old = input::parseControlsSection(first);
    check(set && set->brakeReverses == false && old && old->hasCustom && !old->brakeReverses,
          "Controls section: HOLD BRAKE TO REVERSE kept; version 1 still read");
    std::vector<uint8_t> later = bytes;
    later[0] = 3;
    check(!input::parseControlsSection(later) &&
              !input::parseControlsSection(std::vector<uint8_t>(bytes.begin(), bytes.end() - 3)),
          "Controls section: a later version or a cut one is not read");
}

int main() {
    using platform::GamepadAxis;
    using platform::Key;

    testPromptDevice();
    testControlsSection();

    std::vector<std::string> unknown;
    const auto maps = input::parseControls(kControls, &unknown);
    check(maps.size() == 4, "four maps parsed");
    check(core::latin1ToUtf8("R\xfc"
                             "ckw\xe4rts",
                             true) ==
              "R\xc3\x9c"
              "CKW\xc3\x84RTS",
          "the controls files' Latin-1 names as UTF-8 capitals");
    check(unknown.empty(), "no unsupported controls (ACTION_MAP sections are skipped, not reported)");

    input::Actions actions(maps, "DRIVER1");
    check(actions.bindingCount() == 5, "five bindings in DRIVER1");

    platform::Devices d;
    // Keyboard steering ramps up at Attack per second and back at Decay.
    d.keys[size_t(Key::Right)] = true;
    actions.update(d, 0.2);
    check(near(actions.value("STEERING"), 0.3f), "right key: 1.5/s for 0.2 s = 0.3");
    actions.update(d, 1.0);
    check(near(actions.value("STEERING"), 1.0f), "right key held: full right");
    d.keys[size_t(Key::Right)] = false;
    actions.update(d, 0.1);
    check(near(actions.value("STEERING"), 0.7f), "released: falls at 3/s");
    actions.update(d, 1.0);
    check(near(actions.value("STEERING"), 0.0f), "released: back to centre");

    // A wheel axis with a 0.1 deadzone, rescaled to the full range.
    d.joysticks.push_back({"wheel", {-0.55f}, {}});
    actions.update(d, 0.016);
    check(near(actions.value("STEERING"), -0.5f), "wheel at -0.55: -0.5 after the deadzone");
    d.joysticks[0].axes[0] = 0.05f;
    actions.update(d, 0.016);
    check(near(actions.value("STEERING"), 0.0f), "wheel inside the deadzone: 0");

    // Gamepad trigger and a half-axis digital action.
    platform::Gamepad pad;
    pad.axes[size_t(GamepadAxis::RightTrigger)] = 0.75f;
    pad.axes[size_t(GamepadAxis::RightY)] = -0.9f;
    d.gamepads.push_back(pad);
    actions.update(d, 0.016);
    check(near(actions.value("THROTTLE"), 0.55f / 0.8f), "right trigger drives throttle, past the 0.2 dead zone");
    check(actions.active("REAR_VIEW"), "right stick down: rear view");

    {
        // Menus on a Nintendo-layout pad: A (East) confirms, B (South) goes
        // back; driving stays by place; other pads unchanged.
        using platform::GamepadButton;
        const auto both = input::parseControls(
            "[BeginActionMap]\nName UI\n"
            "[BeginAction]\nName SELECT\nType DIGITAL\nControl GAMEPAD_A\n[EndAction]\n"
            "[BeginAction]\nName BACK\nType DIGITAL\nControl GAMEPAD_B\n[EndAction]\n"
            "[EndActionMap]\n"
            "[BeginActionMap]\nName DRIVER1\n"
            "[BeginAction]\nName NITRO\nType DIGITAL\nControl GAMEPAD_A\n[EndAction]\n"
            "[EndActionMap]\n");
        input::Actions ui(both, "UI"), drive(both, "DRIVER1");
        platform::Devices pads;
        platform::Gamepad nintendo;
        nintendo.family = platform::GamepadFamily::LettersMirrored;
        nintendo.buttons[size_t(GamepadButton::East)] = true;
        pads.gamepads.push_back(nintendo);
        ui.update(pads, 0.016);
        drive.update(pads, 0.016);
        check(ui.active("SELECT") && !ui.active("BACK"), "Nintendo pad, A (East): menus confirm");
        check(!drive.active("NITRO"), "Nintendo pad, A (East): driving's South binding not pressed");
        pads.gamepads[0].buttons = {};
        pads.gamepads[0].buttons[size_t(GamepadButton::South)] = true;
        ui.update(pads, 0.016);
        drive.update(pads, 0.016);
        check(ui.active("BACK") && !ui.active("SELECT"), "Nintendo pad, B (South): menus go back");
        check(drive.active("NITRO"), "Nintendo pad, B (South): driving's South binding");
        pads.gamepads[0].family = platform::GamepadFamily::Letters;
        ui.update(pads, 0.016);
        check(ui.active("SELECT") && !ui.active("BACK"), "Xbox pad, A (South): menus confirm");
    }

    {
        // The game's bindings (controls.md, "How a binding reads"): no
        // Deadzone is 0.2, a Deadzone of 0.01 too; Saturation reads 1.
        const auto sticks = input::parseControls(
            "[BeginActionMap]\nName DRIVER1\n"
            "[BeginAction]\nName DRIVER_CAMERA_PAN\nType ANALOGUE\nControl GAMEPAD_RIGHT_THUMB_X\n[EndAction]\n"
            "[BeginAction]\nName STEERING\nType ANALOGUE\nControl GAMEPAD_LEFT_THUMB_X\nDeadzone 0.01\n[EndAction]\n"
            "[BeginAction]\nName LOOK\nType ANALOGUE\nControl GAMEPAD_LEFT_THUMB_Y\nDeadzone 0.1\n"
            "Saturation 0.6\n[EndAction]\n"
            "[BeginAction]\nName LEFT\nType DIGITAL\nControl GAMEPAD_RIGHT_THUMB_Y\nSign NEGATIVE\n"
            "Deadzone 0.4\n[EndAction]\n"
            "[BeginAction]\nName UP\nType DIGITAL\nControl GAMEPAD_RIGHT_THUMB_Y\n[EndAction]\n"
            "[EndActionMap]\n");
        input::Actions a(sticks, "DRIVER1");
        platform::Devices pd;
        pd.gamepads.resize(1);
        auto& axes = pd.gamepads[0].axes;
        axes[size_t(GamepadAxis::RightX)] = 0.2f;
        axes[size_t(GamepadAxis::LeftX)] = 0.6f;
        axes[size_t(GamepadAxis::LeftY)] = 0.35f;
        axes[size_t(GamepadAxis::RightY)] = -0.45f;
        a.update(pd, 0.016);
        check(a.value("DRIVER_CAMERA_PAN") == 0.0f, "a right stick resting at 0.2: no pan");
        check(near(a.value("STEERING"), 0.5f), "Deadzone 0.01 reads as 0.2: 0.6 steers 0.5");
        check(near(a.value("LOOK"), 0.5f), "Saturation 0.6, dead zone 0.1: 0.35 reads 0.5");
        check(a.active("LEFT") && !a.active("UP"), "an axis as a button: past the dead zone, its side only");
        axes[size_t(GamepadAxis::RightX)] = -1.0f;
        axes[size_t(GamepadAxis::LeftY)] = 0.9f;
        axes[size_t(GamepadAxis::RightY)] = -0.4f;
        a.update(pd, 0.016);
        check(near(a.value("DRIVER_CAMERA_PAN"), -1.0f), "the right stick pushed fully: full pan");
        check(near(a.value("LOOK"), 1.0f), "past Saturation: 1");
        check(!a.active("LEFT"), "an axis at the dead zone: not pressed");
    }

    {
        // Keyboard steering against the way it leans starts from the
        // centre, then ramps at Attack.
        input::Actions keys(maps, "DRIVER1");
        platform::Devices kd;
        kd.keys[size_t(Key::Right)] = true;
        keys.update(kd, 0.4);
        check(near(keys.value("STEERING"), 0.6f), "right for 0.4 s: 0.6");
        kd.keys[size_t(Key::Right)] = false;
        kd.keys[size_t(Key::Left)] = true;
        keys.update(kd, 0.2);
        check(near(keys.value("STEERING"), -0.3f), "then left for 0.2 s: from 0, -0.3");
    }

    // One-shot: active on the frame the press starts only.
    d.keys[size_t(Key::PageDown)] = true;
    actions.update(d, 0.016);
    check(actions.active("GEAR_UP"), "page down: gear up fires");
    actions.update(d, 0.016);
    check(!actions.active("GEAR_UP"), "held: gear up does not repeat");
    d.keys[size_t(Key::PageDown)] = false;
    actions.update(d, 0.016);
    d.keys[size_t(Key::PageDown)] = true;
    actions.update(d, 0.016);
    check(actions.active("GEAR_UP"), "pressed again: fires again");

    // Seats: player 2 reads only the second gamepad.
    {
        input::Actions player2(maps, "DRIVER1", input::Seat::player(1));
        platform::Devices two;
        two.keys[size_t(Key::Right)] = true;  // player 1's keyboard
        platform::Gamepad first, second;
        first.axes[size_t(GamepadAxis::RightTrigger)] = 1.0f;
        second.axes[size_t(GamepadAxis::RightTrigger)] = 0.25f;
        two.gamepads = {first, second};
        player2.update(two, 1.0);
        check(near(player2.value("THROTTLE"), 0.05f / 0.8f), "player 2: second gamepad's trigger");
        check(near(player2.value("STEERING"), 0.0f), "player 2: not the keyboard");
    }

    // User bindings replace the game's for the actions they list.
    {
        auto withUser = maps;
        input::applyUserControls(withUser, input::parseControls(R"(
[BeginActionMap]
Name DRIVER1
[BeginAction]
Name THROTTLE
Type ANALOGUE
Control KEY_W
[EndAction]
[EndActionMap]
)"));
        input::Actions user(withUser, "DRIVER1");
        platform::Devices u;
        platform::Gamepad p;
        p.axes[size_t(GamepadAxis::RightTrigger)] = 1.0f;
        u.gamepads = {p};
        user.update(u, 0.016);
        check(near(user.value("THROTTLE"), 0.0f), "user file: the trigger no longer drives throttle");
        u.keys[size_t(Key::W)] = true;
        user.update(u, 0.016);
        check(near(user.value("THROTTLE"), 1.0f), "user file: W does");
        check(user.bindingCount() == 5, "user file: other actions keep their bindings");
    }

    {
        // The CONTROLS page's file: written back, it reads the same.
        const std::string written = input::writeControls(maps);
        const auto again = input::parseControls(written);
        bool same = again.size() == maps.size();
        for (size_t m = 0; same && m < maps.size(); ++m) {
            same = again[m].name == maps[m].name && again[m].bindings.size() == maps[m].bindings.size();
            for (size_t b = 0; same && b < maps[m].bindings.size(); ++b) {
                const input::Binding &x = maps[m].bindings[b], &y = again[m].bindings[b];
                same = x.action == y.action && x.analogue == y.analogue && x.control.kind == y.control.kind &&
                       x.control.index == y.control.index && x.control2.kind == y.control2.kind &&
                       x.control2.index == y.control2.index && x.sign == y.sign && x.oneShot == y.oneShot &&
                       near(x.attack, y.attack) && near(x.decay, y.decay) && near(x.deadzone, y.deadzone);
            }
        }
        check(same, "controls written and read back are the same");

        // The same in TOML (the user's controls.toml, the presets): each
        // map's actions keep their bindings in order (maps of one name as one).
        const auto sameBinding = [](const input::Binding& x, const input::Binding& y) {
            return x.action == y.action && x.analogue == y.analogue && x.control.kind == y.control.kind &&
                   x.control.index == y.control.index && x.control2.kind == y.control2.kind &&
                   x.control2.index == y.control2.index && x.sign == y.sign && x.oneShot == y.oneShot &&
                   near(x.attack, y.attack) && near(x.decay, y.decay) && near(x.deadzone, y.deadzone);
        };
        const auto byAction = [](const std::vector<input::ActionMap>& ms) {
            std::map<std::string, std::vector<input::Binding>> out;
            for (const input::ActionMap& m : ms) {
                for (const input::Binding& b : m.bindings) out[m.name + "/" + b.action].push_back(b);
            }
            return out;
        };
        const auto fromToml = input::parseControlsToml(input::writeControlsToml(maps), "controls.toml");
        const auto want = byAction(maps), got = byAction(fromToml);
        bool sameToml = want.size() == got.size();
        for (const auto& [key, list] : want) {
            const auto it = got.find(key);
            sameToml = sameToml && it != got.end() && it->second.size() == list.size();
            for (size_t i = 0; sameToml && i < list.size(); ++i) sameToml = sameBinding(list[i], it->second[i]);
        }
        check(sameToml && !maps.empty(), "controls written and read back in TOML are the same");
        const auto parsedBoth = input::parseControlsFile("[DRIVER1]\nNITRO = [ { control = \"KEY_N\" } ]\n", "a.toml");
        check(
            parsedBoth.size() == 1 && parsedBoth[0].bindings.size() == 1 && parsedBoth[0].bindings[0].action == "NITRO",
            "a .toml controls file is read as TOML");
        bool threw = false;
        try {
            input::parseControlsToml("[DRIVER1]\nNITRO = [ { contrl = \"KEY_N\" } ]\n", "bad.toml");
        } catch (const std::exception&) {
            threw = true;
        }
        check(threw, "a misspelt binding field is an error");

        // An empty list unbinds the action: the game's bindings of it go,
        // and writing keeps it unbound.
        {
            std::vector<input::ActionMap> game = input::parseControlsToml(
                "[DRIVER1]\nNITRO = [ { control = \"KEY_N\" } ]\nHANDBRAKE = [ { control = \"KEY_SPACE\" } ]\n",
                "game.toml");
            const auto user = input::parseControlsToml("[DRIVER1]\nNITRO = []\n", "user.toml");
            input::applyUserControls(game, user);
            const bool nitroGone = std::none_of(game[0].bindings.begin(), game[0].bindings.end(),
                                                [](const input::Binding& b) { return b.action == "NITRO"; });
            const auto again = input::parseControlsToml(input::writeControlsToml(user), "again.toml");
            check(user[0].cleared == std::vector<std::string>{"NITRO"} && nitroGone && game[0].bindings.size() == 1 &&
                      again.size() == 1 && again[0].cleared == user[0].cleared,
                  "NITRO = [] unbinds the game's NITRO and is written back as []");
        }

        const auto labels = input::parseActionLabels(
            "[BeginAction]\nName STEERING\nControl \"DIAXIS_DRIVINGR_STEER 'Steering'\"\n[EndAction]\n"
            "[BeginAction]\nName STEERING\nType ANALOGUE\nControl \"DIKEYBOARD_LEFT 'Steer Left'\"\n"
            "Control2 \"DIKEYBOARD_RIGHT 'Steer Right'\"\n[EndAction]\n");
        check(labels.count("STEERING") && labels.at("STEERING").control == "Steer Left" &&
                  labels.at("STEERING").control2 == "Steer Right",
              "the game's names of an action's controls");

        using F = platform::GamepadFamily;
        const input::Control south{input::Control::Kind::GamepadButton, int(platform::GamepadButton::South)};
        const input::Control trigger{input::Control::Kind::GamepadAxis, int(platform::GamepadAxis::RightTrigger)};
        check(input::displayName(south, F::Letters) == "A" && input::displayName(south, F::Shapes) == "CROSS" &&
                  input::displayName(trigger, F::Shapes) == "R2" &&
                  input::displayName(input::parseControl("KEY_PGUP"), F::Letters) == "PAGE UP",
              "controls named for the player by pad family");
    }

    std::printf("%s (%d failure(s))\n", failures ? "FAILED" : "passed", failures);
    {
        // Split screen's devices (input/split_seats.h): the keyboard and a
        // pad, or two pads; player 2 claims a pad with START.
        platform::Devices d;
        d.keyboard = true;
        check(!input::splitScreenPossible(d), "split screen: the keyboard alone is one player");
        d.gamepads.resize(1);
        check(input::splitScreenPossible(d) && input::splitClaim(d) == -1, "split screen: keyboard and a pad");
        d.gamepads[0].buttons[size_t(platform::GamepadButton::Start)] = true;
        const auto [p1, p2] = input::splitSeats(d, input::splitClaim(d));
        check(input::splitClaim(d) == 0 && p1.keyboard && p1.gamepad == -1 && p2.gamepad == 0 && !p2.keyboard,
              "split screen: the only pad's START makes it player 2's, player 1 keeps the keyboard");
        d.gamepads.resize(2);
        check(input::splitClaim(d) == -1, "split screen: with two pads the first is player 1's");
        d.gamepads[1].buttons[size_t(platform::GamepadButton::Start)] = true;
        const auto [q1, q2] = input::splitSeats(d, input::splitClaim(d));
        check(input::splitClaim(d) == 1 && q1.gamepad == 0 && q2.gamepad == 1, "split screen: the second pad's START");
        d.keyboard = false;
        d.gamepads.resize(1);
        check(!input::splitScreenPossible(d), "split screen: a console needs two pads");
        {
            // A lone Joy-Con's + / -: a tap pauses, held a second resets.
            const auto two = input::parseControlsToml(R"([DRIVER1]
PAUSE = [ { control = "GAMEPAD_START", tap = 1.0 } ]
RESET = [ { control = "GAMEPAD_START", hold = 1.0 } ]
)",
                                                      "test", nullptr);
            input::Actions a(two, "DRIVER1");
            platform::Devices pad;
            pad.gamepads.resize(1);
            bool& start = pad.gamepads[0].buttons[size_t(platform::GamepadButton::Start)];
            start = true;
            a.update(pad, 0.1);
            check(!a.active("PAUSE") && !a.active("RESET"), "tap / hold: nothing while pressed");
            start = false;
            a.update(pad, 0.016);
            check(a.active("PAUSE") && !a.active("RESET"), "tap / hold: let go soon, PAUSE");
            a.update(pad, 0.016);
            check(!a.active("PAUSE"), "tap / hold: once");
            start = true;
            a.update(pad, 0.6);
            a.update(pad, 0.6);
            check(a.active("RESET") && !a.active("PAUSE"), "tap / hold: held a second, RESET");
            a.update(pad, 0.5);
            check(!a.active("RESET"), "tap / hold: RESET once per hold");
            start = false;
            a.update(pad, 0.016);
            check(!a.active("PAUSE"), "tap / hold: let go after a hold, no PAUSE");
            // The press that closed the pause menu: spent, neither on.
            start = true;
            a.update(pad, 0.016);
            a.spendPresses();
            a.update(pad, 1.5);
            check(!a.active("RESET"), "spent: held on, no RESET");
            start = false;
            a.update(pad, 0.016);
            check(!a.active("PAUSE"), "spent: let go, no PAUSE");
            start = true;
            a.update(pad, 0.1);
            start = false;
            a.update(pad, 0.016);
            check(a.active("PAUSE"), "spent: the next tap pauses again");
        }
        d.controllersSplittable = true;
        check(input::splitScreenPossible(d), "split screen: a Joy-Con pair that can be split offers it");
        d.gamepads[0].buttons[size_t(platform::GamepadButton::Start)] = true;
        check(input::splitClaim(d) == -1, "split screen: a pair not split yet cannot be claimed by player 2");
    }
    {
        // Touch gestures, on a 2:1 screen (x distances count double).
        using K = platform::PointerEvent::Kind;
        const auto ev = [](K k, uint64_t id, float x, float y) { return platform::PointerEvent{k, {id, x, y}}; };
        input::Gestures g;
        auto out = g.update({ev(K::Down, 1, 0.5f, 0.5f)}, 0.0, 2.0f);
        check(out.empty(), "gestures: a finger down is nothing yet");
        out = g.update({ev(K::Move, 1, 0.505f, 0.51f), ev(K::Up, 1, 0.505f, 0.51f)}, 0.2, 2.0f);
        check(out.size() == 1 && out[0].kind == input::Gesture::Kind::Tap && out[0].x == 0.5f,
              "gestures: down and up close by, soon: a tap where it went down");
        g.update({ev(K::Down, 2, 0.5f, 0.5f)}, 1.0, 2.0f);
        out = g.update({ev(K::Up, 2, 0.5f, 0.5f)}, 2.0, 2.0f);
        check(out.empty(), "gestures: held too long, no tap");
        g.update({ev(K::Down, 3, 0.5f, 0.5f)}, 3.0, 2.0f);
        out = g.update({ev(K::Move, 3, 0.47f, 0.5f)}, 3.1, 2.0f);  // 0.06 heights left: not yet
        check(out.empty(), "gestures: a short slide is no swipe yet");
        out = g.update({ev(K::Move, 3, 0.45f, 0.51f), ev(K::Move, 3, 0.40f, 0.52f)}, 3.2, 2.0f);
        check(out.size() == 2 && out[0].kind == input::Gesture::Kind::Swipe && out[0].dx == -1 && out[0].dy == 0 &&
                  out[1].dx == -1,
              "gestures: further, a swipe left, and a step more (0.2 heights: 0.1, then 0.06 on)");
        out = g.update({ev(K::Move, 3, 0.43f, 0.52f)}, 3.25, 2.0f);  // back to -0.14: 0.02 short of a step back
        check(out.empty(), "gestures: back less than a step: nothing");
        out = g.update({ev(K::Move, 3, 0.49f, 0.52f)}, 3.28, 2.0f);  // -0.02: two steps back (from -0.16)
        check(out.size() == 2 && out[0].dx == 1 && out[1].dx == 1, "gestures: dragged back: steps the other way");
        out = g.update({ev(K::Up, 3, 0.49f, 0.52f)}, 3.3, 2.0f);
        check(out.empty(), "gestures: a swiped finger lifted taps nothing");
        g.update({ev(K::Down, 4, 0.2f, 0.2f), ev(K::Down, 5, 0.8f, 0.8f)}, 4.0, 2.0f);
        out = g.update({ev(K::Move, 4, 0.2f, 0.32f), ev(K::Up, 5, 0.8f, 0.8f)}, 4.1, 2.0f);
        check(out.size() == 2 && out[0].kind == input::Gesture::Kind::Swipe && out[0].dy == 1 &&
                  out[1].kind == input::Gesture::Kind::Tap && out[1].x == 0.8f,
              "gestures: two fingers, a swipe down and a tap");
        g.capture(6);
        g.update({ev(K::Down, 6, 0.5f, 0.5f)}, 5.0, 2.0f);
        out = g.update({ev(K::Move, 6, 0.5f, 0.8f), ev(K::Up, 6, 0.5f, 0.8f)}, 5.1, 2.0f);
        check(out.empty(), "gestures: a captured finger (a bar held) swipes and taps nothing");
        g.update({ev(K::Down, 6, 0.5f, 0.5f)}, 6.0, 2.0f);
        out = g.update({ev(K::Up, 6, 0.5f, 0.5f)}, 6.1, 2.0f);
        check(out.size() == 1 && out[0].kind == input::Gesture::Kind::Tap, "gestures: ... let go, it taps again");
    }
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
