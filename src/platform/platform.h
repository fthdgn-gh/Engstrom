#pragma once

// Platform interface: a window, input devices and time. Implemented once per
// target (platform/sdl3 now; a Vita backend later). Game code uses only this
// file. See docs/port/architecture.md.

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace platform {

// Viewer-level input gathered since the previous pollEvents() call: mouse
// gestures and a few keys. Game input goes through Devices and the action
// layer (src/input/).
struct InputState {
    bool quitRequested = false;  // the window was closed
    bool keyEscape = false;      // Esc pressed this frame (the viewer quits on it; the game reads it as BACK)
    bool touched = false;        // a finger went down on the screen this frame (a phone's only "any key")
    // Mouse movement in pixels while the left / right button is held.
    float dragX = 0, dragY = 0;
    float panX = 0, panY = 0;
    float wheel = 0;  // positive = away from the user
    // The mouse (not the one a system makes of a finger) moved this frame
    // with no button held: where it is, as fractions of the window (the
    // menus take what is under it).
    bool hovered = false;
    float hoverX = 0, hoverY = 0;
    bool hoverScripted = false;  // ... by Window::scriptHover, not the mouse
    bool mouseBack = false;  // its right button or its back button pressed (the menus' BACK)
    // Keys pressed this frame (edge-triggered), for simple viewer controls.
    bool keyNext = false, keyPrevious = false, keyReset = false, keyPaint = false;
    bool keyScreenshot = false;  // F12 (not bound by the game's racing controls)
    bool keyHud = false;         // H: show or hide the race HUD
    bool keyCamera = false;      // C: the game's chase camera or the viewer's orbiting one
    // Typed on the system's keyboard while Window::setTextInput has it up:
    // UTF-8, '\b' a backspace, '\n' its Enter. (Its keys are no keys then.)
    std::string typed;
};

// Keys the game's controls files can name (the action layer maps their
// DirectInput names, e.g. KEY_NEXT, onto these).
enum class Key : uint8_t {
    // clang-format off
    A, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
    Num0, Num1, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9,
    F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
    Up, Down, Left, Right, Space, Return, Escape, Tab, Backspace,
    Insert, Delete, Home, End, PageUp, PageDown,
    LeftControl, RightControl, LeftShift, RightShift, LeftAlt, RightAlt,
    Comma, Period, Minus, Equals,
    Numpad0, Numpad1, Numpad2, Numpad3, Numpad4, Numpad5, Numpad6, Numpad7, Numpad8, Numpad9,
    Count
    // clang-format on
};

// A standard gamepad (by position: SDL maps every pad layout onto it,
// south, east, west, north). Sticks -1..1 with +y up; triggers 0..1.
enum class GamepadAxis : uint8_t { LeftX, LeftY, RightX, RightY, LeftTrigger, RightTrigger, Count };
enum class GamepadButton : uint8_t {
    South,
    East,
    West,
    North,  // A, B, X, Y on a pad with the letters layout
    Back,
    Guide,
    Start,
    LeftStick,
    RightStick,  // stick clicks
    LeftShoulder,
    RightShoulder,
    DpadUp,
    DpadDown,
    DpadLeft,
    DpadRight,
    Count
};

// The pad's face-button layout, which its buttons are named after:
// letters (A bottom, B right, X left, Y top), the same letters mirrored (B
// bottom, A right, Y left, X top), or shapes (cross, circle, square,
// triangle). Other: as Letters.
enum class GamepadFamily : uint8_t { Letters, Shapes, LettersMirrored, Other };

struct Gamepad {
    std::string name;
    GamepadFamily family = GamepadFamily::Other;
    std::array<float, size_t(GamepadAxis::Count)> axes{};
    std::array<bool, size_t(GamepadButton::Count)> buttons{};
    // A lone Joy-Con held sideways (the Switch): few buttons, its own layout
    // (config/controls-switch-joycon.toml).
    bool sideways = false;
};

// Any other game controller: wheels, pedals, flight sticks. Raw axes (-1..1)
// and buttons in the device's own order.
struct Joystick {
    std::string name;
    std::vector<float> axes;
    std::vector<bool> buttons;
};

// The current state of every input device.
// A finger on the screen, or the mouse while its left button is held (a
// finger of its own): where, as fractions of the window (0..1 across, down).
struct Pointer {
    static constexpr uint64_t kMouse = ~uint64_t(0);  // the mouse's id
    uint64_t id = 0;
    float x = 0, y = 0;
};
struct PointerEvent {
    enum class Kind : uint8_t { Down, Move, Up };
    Kind kind = Kind::Down;
    Pointer at;
    // An Up the system made, not the finger (Android took it for its back
    // gesture): no tap.
    bool canceled = false;
};

struct Devices {
    bool keyboard = true;  // one is attached (a console or a handheld may have none)
    std::array<bool, size_t(Key::Count)> keys{};
    std::vector<Gamepad> gamepads;
    std::vector<Joystick> joysticks;
    // One controller that can become two players' (the Switch: a pair of
    // Joy-Cons, each held sideways): Window::arrangeControllers splits it.
    bool controllersSplittable = false;
    std::vector<Pointer> pointers;            // down now
    std::vector<PointerEvent> pointerEvents;  // since the last pollEvents(), in order
    bool touchscreen = false;                 // the screen takes fingers (a phone's, a tablet's, the Vita's)
    // The way up as the screen sees it (a phone's accelerometer: gravity
    // reversed, in g), x right, y up, z out of the screen; `tilt` false
    // when there is none.
    bool tilt = false;
    float up[3] = {0, 1, 0};
    // The window's edges nothing should be drawn under (a phone's camera
    // cutout, rounded corners): left, top, right, bottom, as fractions of
    // the window.
    float safeInsets[4] = {0, 0, 0, 0};
};

// Force feedback on a wheel, in the game's own vocabulary (DirectInput's
// effects): each effect sits in a numbered slot and is updated in place
// while it runs. Levels are 0..1 (the game's 0..10000), forces -1..1,
// positive to the right. See docs/formats/force-feedback.md.
class ForceFeedback {
public:
    virtual ~ForceFeedback() = default;
    virtual std::string deviceName() const = 0;
    virtual void setGain(float gain) = 0;  // overall strength 0..1
    // A condition on the steering: a spring pulling to the centre, or a
    // damper resisting speed; `coefficient` and `saturation` 0..1.
    enum class Condition { Spring, Damper };
    virtual void condition(int slot, Condition kind, float coefficient, float saturation) = 0;
    // A steady push; for `milliseconds` (0: until changed or stopped).
    virtual void constant(int slot, float force, float milliseconds = 0.0f) = 0;
    // A periodic push of `magnitude` 0..1, its period in milliseconds; for
    // `milliseconds` (0: until stopped), fading out over `fadeMs` at its end.
    enum class Wave { Square, Triangle };
    virtual void periodic(int slot, Wave wave, float magnitude, float periodMs, float milliseconds = 0.0f,
                          float fadeMs = 0.0f) = 0;
    virtual void stop(int slot) = 0;
    virtual void stopAll() = 0;
};

class Window {
public:
    virtual ~Window() = default;

    // Processes pending OS events, fills `input` and refreshes devices().
    virtual void pollEvents(InputState& input) = 0;

    // Device state as of the last pollEvents().
    virtual const Devices& devices() const = 0;

    // Holds `key` down (or lets it go) as if pressed, from the next
    // pollEvents(): scripted input for tests (engstrom --keys), seen only by
    // this window; the keyboard's own keys still count.
    virtual void scriptKey(Key key, bool down) = 0;
    // The same for a virtual pad (the letters layout), listed after the real
    // pads once a script has used it: a button held or let go, an axis set.
    virtual void scriptPadButton(GamepadButton button, bool down) = 0;
    virtual void scriptPadAxis(GamepadAxis axis, float value) = 0;
    // The virtual pad plugged in or out (out: no longer listed).
    virtual void scriptPadConnected(bool connected) = 0;
    // A finger of the script's (one) put down, moved or lifted at x, y
    // (fractions of the window).
    virtual void scriptPointer(PointerEvent::Kind kind, float x, float y) = 0;
    // The mouse moved there (no button held), as the next pollEvents says;
    // its wheel turned `notches` (positive away from the user).
    virtual void scriptHover(float x, float y) {
        (void)x, (void)y;
    }
    virtual void scriptWheel(float notches) { (void)notches; }
    // The races keep the mouse's cursor hidden; the menus show it while the
    // mouse is used and hide it when a key, a pad or a finger is.
    virtual void setCursorInRace(bool inRace) { (void)inRace; }
    // The system's own keyboard on the screen (a phone's), for a text being
    // entered, or put away; what it types comes in InputState::typed.
    // `password`: one shown as stars. `area`: where the text shows (x, y,
    // width, height as fractions of the window; width 0: unknown), which
    // the system keeps in view above its keyboard. Where the system has
    // none, nothing. A tap while it is wanted brings it back (the player
    // closed it).
    virtual void setTextInput(bool wanted, bool password, const std::array<float, 4>& area) {
        (void)wanted, (void)password, (void)area;
    }
    // Whether the system has such a keyboard to show.
    virtual bool hasScreenKeyboard() const { return false; }

    // Rumbles gamepad `index` (as in devices().gamepads): low- and
    // high-frequency motors 0..1, for `milliseconds`. Ignored when the pad
    // has no motors.
    virtual void rumble(size_t index, float low, float high, uint32_t milliseconds) = 0;

    // The first force-feedback wheel or joystick, or nullptr if there is none.
    virtual ForceFeedback* forceFeedback() = 0;

    // Controllers for `players` players, where the system arranges them
    // (the Switch: its controller screen, or a Joy-Con pair split in two);
    // true when that many are there after. Elsewhere nothing to do: false.
    virtual bool arrangeControllers(int players) {
        (void)players;
        return false;
    }
    // Back to one player's after arrangeControllers (the Switch: the
    // Joy-Cons it split made one controller again).
    virtual void rejoinControllers() {}

    // A folder for the user's settings (e.g. their controls file), created on
    // demand; ends with a path separator. Empty if the system offers none.
    virtual std::string settingsFolder() const = 0;

    // Seconds since the window was created.
    virtual double timeSeconds() const = 0;

    // Its drawable size in pixels (a full-screen window's is the screen's).
    virtual void pixelSize(int& width, int& height) const = 0;
    // A window of `width` x `height`, or the full screen at the desktop's
    // own mode.
    virtual void setDisplay(int width, int height, bool fullscreen) = 0;
    // The window's icon (title bar, task bar, dock where the system takes
    // it from the window): `rgba` is width x height pixels, 4 bytes each.
    virtual void setIcon(int width, int height, const uint8_t* rgba) = 0;

    // Backend-specific handle for the graphics backend (SDL_Window* for sdl3).
    virtual void* nativeHandle() const = 0;
};

// Creates the application window: `width` x `height`, or with `fullscreen`
// the whole screen at the desktop's own mode. Throws std::runtime_error on
// failure.
std::unique_ptr<Window> createWindow(const std::string& title, int width, int height, bool fullscreen = false);

// The main display's desktop size in pixels; false when not known.
bool desktopSize(int& width, int& height);
// Whether the display can be changed (a window's size, a window or the full
// screen): only on desktop systems; consoles, handhelds and phones always
// draw the whole screen at its own size.
bool displayChangeable();

// The user's folder (settings, controls, Engstrom's profile copies; as
// Window::settingsFolder), usable before a window exists. In order: the one
// useSettingsFolder named (--settings), a `user` folder next to the
// executable when there is one (portable), else the system's for Engstrom
// (defaultSettingsFolder). Ends with a path separator; empty if none.
// docs/port/building.md, "Where Engstrom keeps its files".
std::string settingsFolder();
void useSettingsFolder(const std::string& folder);

// Backend: the system's folder for Engstrom's files (created), and the
// executable's folder; each ends with a path separator, empty if none.
std::string defaultSettingsFolder();
std::string executableFolder();
// The target this build is for, as the build folders name it: windows-x64,
// linux-arm64, ps5, vita... (config/defaults/<target>.toml, the controls
// presets offered only on some targets).
std::string target();
// Backend: where the system expects the player to have put the Juiced files,
// in the order to try (the PS5's /data/engstrom...); none on a
// desktop, where the player names the folder or Engstrom finds it.
std::vector<std::string> gameFolderHints();
// Backend: the first of them as the player finds it (iOS: the Files app's
// name for the app's folder); its path elsewhere.
std::string gameFolderShown();
// Backend: whether the player can start Engstrom with arguments (--game):
// a desktop's; not a phone's or a console's.
bool hasCommandLine();
// Backend: choosing the game's folder with the system's own picker (Android,
// whose apps cannot read other folders by path; iOS; macOS's folder
// dialog): whether there is one.
bool canPickGameFolder();
// The folder chosen with it before: its path (served through core::storage),
// "" when none was. `readable` false: one was, but can no longer be read.
std::string pickedGameFolder(bool& readable);
// Opens the picker over Engstrom; folderPickState says how it went.
void pickGameFolder();
// Lets go of the folder chosen (a folder given with --game replaces it).
void forgetPickedGameFolder();
// The program's end, from main: returns `code` to be returned, or ends the
// process itself where returning would not (iOS: SDL keeps the app alive
// after main returns, on a black screen; the player chose QUIT closing the
// app there as on the other systems, 2026-12-17).
int endProgram(int code);
enum class FolderPick { Open, Chosen, Cancelled };
FolderPick folderPickState();
// Waits `seconds` while the picker is up, letting the system run it (iOS's
// picker is drawn by another process through the app's main run loop,
// which a plain sleep starves: a black screen). Elsewhere a sleep.
void waitForFolderPick(float seconds);
// The system's languages, most preferred first, as ISO 639 codes ("en",
// "fr", ...); empty when it does not say.
std::vector<std::string> preferredLanguages();
// Backend: a note on the memory left, for the log (the PS5's free flexible
// memory, its title's own heap); empty where the system has none to give.
std::string memoryNote();

} // namespace platform
