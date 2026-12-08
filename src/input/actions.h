#pragma once

// The action layer: game code asks for actions by the game's own names
// (STEERING, THROTTLE, GEAR_UP, ...) and never sees devices. Each frame,
// update() reads every device through the platform layer and evaluates the
// bindings of the active action map. See docs/port/architecture.md, "Input".

#include "input/controls.h"
#include "platform/platform.h"

#include <map>
#include <string>
#include <vector>

namespace core {
class GameFiles;
}

namespace input {

// Which devices a player uses. The game has a hidden two-player split
// screen (docs/formats/startup.md); each player gets their own Actions.
struct Seat {
    bool keyboard = true;   // the keyboard
    int gamepad = 0;        // index of the gamepad in platform::Devices; -1: none
    bool joysticks = true;  // wheels, pedals and other joysticks

    static Seat player(int index) {
        // Player 1: keyboard, wheels, first gamepad. Player 2: second gamepad.
        return index == 0 ? Seat{} : Seat{false, index, false};
    }
};

// The pad button a menu binding reads. Menus on a Nintendo-layout pad
// confirm with A, the right button, and go back with B, the bottom one, as
// that pad's own software does: in the UI map, South and East trade places
// there. Driving stays by place (its bindings are where the thumb is).
platform::GamepadButton menuButton(platform::GamepadButton button, platform::GamepadFamily family);

class Actions {
public:
    // Binds `mapName` (e.g. "DRIVER1", "UI") from parsed controls files; maps
    // of that name from several files are combined (keyboard and joysticks
    // from controls_dx9_e.txt, gamepads from controls_xbox.txt).
    Actions(const std::vector<ActionMap>& maps, const std::string& mapName, Seat seat = Seat{});

    // Reads the devices and advances keyboard ramps by `seconds`.
    void update(const platform::Devices& devices, double seconds);
    // Values from outside the bindings (the touch keys, input::TouchDriving),
    // taken by the next update() as one more binding each: the strongest
    // still wins, and a one-shot action fires once per press of them too.
    // Actions the map does not have are left out.
    void feed(const std::map<std::string, float>& values) { fed_ = values; }

    // Analogue actions: the strongest binding's value; -1..1 for steering,
    // 0..1 for pedals. Digital actions: 1 while held.
    float value(const std::string& action) const;
    // Digital actions: held now. One-shot actions: true only on the frame
    // the press starts.
    bool active(const std::string& action) const;
    // A press under way is spent: a hold / tap binding's button down now
    // fires neither its hold nor, let go, its tap (the press that closed a
    // menu is not the next PAUSE).
    void spendPresses();

    // Every action name of the map, sorted.
    std::vector<std::string> names() const;
    size_t bindingCount() const { return bindings_.size(); }

private:
    struct State {
        float value = 0.0f;
        bool held = false, wasHeld = false, oneShot = false;
    };
    struct Bound {
        Binding binding;
        float ramp = 0.0f;     // the binding's value at the last update
        double heldFor = 0.0;  // a hold / tap binding's button: seconds down
    };

    Seat seat_;
    bool menus_ = false;  // the UI map: pad buttons through menuButton
    std::vector<Bound> bindings_;
    std::map<std::string, State> states_;
    std::map<std::string, float> fed_;  // feed(), for the next update
};

// Loads the game's controls from the install's scripts.dat:
// controls_dx9_<language>.txt (keyboard, game devices) and controls_xbox.txt
// (gamepads). Language: "e", "f", "g", "i" or "s".
std::vector<ActionMap> loadGameControls(core::GameFiles& files, const std::string& language = "e");

// Applies a user's bindings, written in the same syntax: for every action a
// user map lists, its bindings replace the game's bindings of that action in
// the map of the same name (other actions keep the game's). New maps are added.
void applyUserControls(std::vector<ActionMap>& maps, const std::vector<ActionMap>& user);

// The game's controls with the user's file applied (`userFile` may be empty;
// a missing file is reported and ignored).
//
// Where to look for the user's file: `explicitFile` if given, else
// controls.toml in `settingsFolder` if it exists (or an older controls.txt
// in the game's syntax), else none. Either syntax by the file's name
// (parseControlsFile).
std::string userControlsFile(const std::string& explicitFile, const std::string& settingsFolder);

std::vector<ActionMap> loadControls(core::GameFiles& files, const std::string& userFile,
                                    const std::string& language = "e");
// The game's controls with a controls file's text applied over them (a
// preset's or the user's; empty: the game's alone). `source` names it in
// warnings.
std::vector<ActionMap> loadControlsOver(core::GameFiles& files, const std::string& overlay, const std::string& source,
                                        const std::string& language = "e");

} // namespace input
