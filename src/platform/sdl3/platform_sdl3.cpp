// SDL3 implementation of platform::Window.
//
// Input devices: SDL's gamepad API covers XInput, DirectInput, RawInput,
// Windows.Gaming.Input and HIDAPI pads on Windows, evdev on Linux and
// GameController on macOS, all with one standard layout. Controllers SDL
// does not recognise as gamepads (wheels, pedals) are read as joysticks.

#include "platform/platform.h"

#include "core/log.h"
#include "core/thread.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <stdexcept>
#include <string_view>
#include <vector>

#ifdef SDL_PLATFORM_ANDROID
#include "android_files.h"
#include "android_picked_folder.h"
#endif
#ifdef SDL_PLATFORM_IOS
#include "ios_picked_folder.h"
#include "ios_window.h"
#endif
#ifdef SDL_PLATFORM_MACOS
#include "macos_picked_folder.h"
#endif

#ifdef __SWITCH__
#include "switch_controllers.h"

#include <switch.h>

// The Switch 2 (homebrew; docs/port/switch2.md), before main (libounce's
// hook, as libnx's): the NRO's romfs, which holds config/ and data/ (SDL's
// base path there is romfs:/).
extern "C" void userAppInit(void) {
    romfsInit();
}
#endif

#ifdef __PROSPERO__
// The PS5's system calls Engstrom makes itself (the homebrew SDK has no headers for them).
extern "C" int sceKernelAvailableFlexibleMemorySize(size_t* size);
extern "C" int sceSystemServiceHideSplashScreen(void);
#endif

#ifdef __vita__
#include <malloc.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/power.h>

#include <cstdlib>
#include <new>
#include <string>

// The C heap, one block taken at start for every Vita program (newlib's
// default is 128 MiB). The extended budget (cmake/vita/vita.cmake) has ~356
// MiB of main memory. With vitaGL (the default) the graphics pools take what
// the heap leaves, less a margin (src/gfx/vitagl), and hold every texture:
// the heap keeps only the game's own data. 96 MiB ran out loading a career
// race (41 MiB in use at its start, a race takes ~34 more) with the main
// pool 138 of 200 MiB free (2026-12-05): 128 MiB, the pool ~168. With
// vkvita the heap held its upload staging too: a race took 64 MiB, and 160
// MiB was set (docs/port/vita.md).
#if ENGSTROM_GFX_VITAGL
constexpr size_t kHeapSize = 128 * 1024 * 1024;
#else
constexpr size_t kHeapSize = 160 * 1024 * 1024;
#endif
extern "C" {
int _newlib_heap_size_user = int(kHeapSize);
}

// A failed allocation logs what the heap could still give in one piece: a
// career race ran out with 114 of 128 MiB free (2026-12-05), so either one
// request was absurd or the free memory was in pieces. The largest piece is
// found by halving tries (only on a failure). VitaSDK's libstdc++ links its
// own operator new first, so this is its new-handler: it reports, then
// stands down, and the allocation throws std::bad_alloc as before.
namespace {
size_t largestFreeBlock() {
    size_t lo = 0, hi = kHeapSize;
    while (hi - lo > 64 * 1024) {
        const size_t mid = lo + (hi - lo) / 2;
        if (void* p = std::malloc(mid)) {
            std::free(p);
            lo = mid;
        } else {
            hi = mid;
        }
    }
    return lo;
}

void reportOutOfMemory() {
    std::set_new_handler(nullptr);
    const struct mallinfo heap = mallinfo();
    core::logError("out of memory: heap " + std::to_string(size_t(heap.uordblks) >> 10) + " KiB in use, " +
                   std::to_string(size_t(heap.fordblks) >> 10) + " KiB free in " + std::to_string(heap.ordblks) +
                   " pieces (beyond its top: not counted), the largest piece that can be had " +
                   std::to_string(largestFreeBlock() >> 10) + " KiB");
}

[[maybe_unused]] const bool outOfMemoryReported = (std::set_new_handler(reportOutOfMemory), true);
} // namespace
#endif

namespace platform {

namespace {

// SDL scancodes for platform::Key, in enum order.
constexpr SDL_Scancode kScancodes[] = {
    SDL_SCANCODE_A,      SDL_SCANCODE_B,         SDL_SCANCODE_C,        SDL_SCANCODE_D,      SDL_SCANCODE_E,
    SDL_SCANCODE_F,      SDL_SCANCODE_G,         SDL_SCANCODE_H,        SDL_SCANCODE_I,      SDL_SCANCODE_J,
    SDL_SCANCODE_K,      SDL_SCANCODE_L,         SDL_SCANCODE_M,        SDL_SCANCODE_N,      SDL_SCANCODE_O,
    SDL_SCANCODE_P,      SDL_SCANCODE_Q,         SDL_SCANCODE_R,        SDL_SCANCODE_S,      SDL_SCANCODE_T,
    SDL_SCANCODE_U,      SDL_SCANCODE_V,         SDL_SCANCODE_W,        SDL_SCANCODE_X,      SDL_SCANCODE_Y,
    SDL_SCANCODE_Z,      SDL_SCANCODE_0,         SDL_SCANCODE_1,        SDL_SCANCODE_2,      SDL_SCANCODE_3,
    SDL_SCANCODE_4,      SDL_SCANCODE_5,         SDL_SCANCODE_6,        SDL_SCANCODE_7,      SDL_SCANCODE_8,
    SDL_SCANCODE_9,      SDL_SCANCODE_F1,        SDL_SCANCODE_F2,       SDL_SCANCODE_F3,     SDL_SCANCODE_F4,
    SDL_SCANCODE_F5,     SDL_SCANCODE_F6,        SDL_SCANCODE_F7,       SDL_SCANCODE_F8,     SDL_SCANCODE_F9,
    SDL_SCANCODE_F10,    SDL_SCANCODE_F11,       SDL_SCANCODE_F12,      SDL_SCANCODE_UP,     SDL_SCANCODE_DOWN,
    SDL_SCANCODE_LEFT,   SDL_SCANCODE_RIGHT,     SDL_SCANCODE_SPACE,    SDL_SCANCODE_RETURN, SDL_SCANCODE_ESCAPE,
    SDL_SCANCODE_TAB,    SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_INSERT,   SDL_SCANCODE_DELETE, SDL_SCANCODE_HOME,
    SDL_SCANCODE_END,    SDL_SCANCODE_PAGEUP,    SDL_SCANCODE_PAGEDOWN, SDL_SCANCODE_LCTRL,  SDL_SCANCODE_RCTRL,
    SDL_SCANCODE_LSHIFT, SDL_SCANCODE_RSHIFT,    SDL_SCANCODE_LALT,     SDL_SCANCODE_RALT,   SDL_SCANCODE_COMMA,
    SDL_SCANCODE_PERIOD, SDL_SCANCODE_MINUS,     SDL_SCANCODE_EQUALS,   SDL_SCANCODE_KP_0,   SDL_SCANCODE_KP_1,
    SDL_SCANCODE_KP_2,   SDL_SCANCODE_KP_3,      SDL_SCANCODE_KP_4,     SDL_SCANCODE_KP_5,   SDL_SCANCODE_KP_6,
    SDL_SCANCODE_KP_7,   SDL_SCANCODE_KP_8,      SDL_SCANCODE_KP_9,
};
static_assert(sizeof kScancodes / sizeof kScancodes[0] == size_t(Key::Count), "one scancode per platform::Key");

// SDL gamepad axes and buttons for platform::GamepadAxis / GamepadButton.
constexpr SDL_GamepadAxis kGamepadAxes[] = {
    SDL_GAMEPAD_AXIS_LEFTX,  SDL_GAMEPAD_AXIS_LEFTY,        SDL_GAMEPAD_AXIS_RIGHTX,
    SDL_GAMEPAD_AXIS_RIGHTY, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,
};
constexpr SDL_GamepadButton kGamepadButtons[] = {
    SDL_GAMEPAD_BUTTON_SOUTH,         SDL_GAMEPAD_BUTTON_EAST,           SDL_GAMEPAD_BUTTON_WEST,
    SDL_GAMEPAD_BUTTON_NORTH,         SDL_GAMEPAD_BUTTON_BACK,           SDL_GAMEPAD_BUTTON_GUIDE,
    SDL_GAMEPAD_BUTTON_START,         SDL_GAMEPAD_BUTTON_LEFT_STICK,     SDL_GAMEPAD_BUTTON_RIGHT_STICK,
    SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_BUTTON_DPAD_UP,
    SDL_GAMEPAD_BUTTON_DPAD_DOWN,     SDL_GAMEPAD_BUTTON_DPAD_LEFT,      SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
};
static_assert(sizeof kGamepadAxes / sizeof kGamepadAxes[0] == size_t(GamepadAxis::Count), "axis table");
static_assert(sizeof kGamepadButtons / sizeof kGamepadButtons[0] == size_t(GamepadButton::Count), "button table");

float normalise(Sint16 v) {
    return std::max(-1.0f, float(v) / 32767.0f);
}

Sint16 level(float v) {
    return Sint16(std::clamp(v, -1.0f, 1.0f) * 32767.0f);
}

// Force feedback through SDL's haptic API (DirectInput force feedback on
// Windows, evdev on Linux, IOKit on macOS).
class SdlForceFeedback final : public ForceFeedback {
public:
    SdlForceFeedback(SDL_Haptic* haptic, std::string name) : haptic_(haptic), name_(std::move(name)) {
        features_ = SDL_GetHapticFeatures(haptic_);
        if (features_ & SDL_HAPTIC_AUTOCENTER) SDL_SetHapticAutocenter(haptic_, 0);  // the game centres itself
        setGain(1.0f);
    }
    ~SdlForceFeedback() override {
        stopAll();
        for (auto& [channel, e] : effects_) SDL_DestroyHapticEffect(haptic_, e.id);
        SDL_CloseHaptic(haptic_);
    }

    std::string deviceName() const override { return name_; }

    void setGain(float gain) override {
        if (features_ & SDL_HAPTIC_GAIN) SDL_SetHapticGain(haptic_, int(std::clamp(gain, 0.0f, 1.0f) * 100.0f));
    }

    void condition(int slot, Condition kind, float coefficient, float saturation) override {
        const Uint16 type = kind == Condition::Spring ? SDL_HAPTIC_SPRING : SDL_HAPTIC_DAMPER;
        if (!(features_ & type)) return;
        SDL_HapticEffect e{};
        e.condition.type = type;
        e.condition.direction = steering();
        e.condition.length = SDL_HAPTIC_INFINITY;
        const Sint16 c = level(std::clamp(coefficient, 0.0f, 1.0f));
        const Uint16 sat = Uint16(std::clamp(saturation, 0.0f, 1.0f) * 65535.0f);
        e.condition.right_coeff[0] = e.condition.left_coeff[0] = c;
        e.condition.right_sat[0] = e.condition.left_sat[0] = sat;
        play(slot, e);
    }

    void constant(int slot, float force, float milliseconds) override {
        if (!(features_ & SDL_HAPTIC_CONSTANT)) return;
        SDL_HapticEffect e{};
        e.constant.type = SDL_HAPTIC_CONSTANT;
        e.constant.direction = steering();
        e.constant.length = length(milliseconds);
        e.constant.level = level(force);
        play(slot, e, milliseconds > 0.0f);
    }

    void periodic(int slot, Wave wave, float magnitude, float periodMs, float milliseconds, float fadeMs) override {
        const Uint16 type = wave == Wave::Square ? SDL_HAPTIC_SQUARE : SDL_HAPTIC_TRIANGLE;
        if (!(features_ & type)) return;
        SDL_HapticEffect e{};
        e.periodic.type = type;
        e.periodic.direction = steering();
        e.periodic.length = length(milliseconds);
        e.periodic.period = Uint16(std::clamp(periodMs, 1.0f, 65535.0f));
        e.periodic.magnitude = level(std::clamp(magnitude, 0.0f, 1.0f));
        e.periodic.fade_length = Uint16(std::clamp(fadeMs, 0.0f, 65535.0f));
        play(slot, e, milliseconds > 0.0f);
    }

    void stop(int slot) override {
        if (auto it = effects_.find(slot); it != effects_.end() && it->second.running) {
            SDL_StopHapticEffect(haptic_, it->second.id);
            it->second.running = false;
        }
    }

    void stopAll() override {
        SDL_StopHapticEffects(haptic_);
        for (auto& [slot, e] : effects_) e.running = false;
    }

private:
    struct Effect {
        int id = -1;
        Uint16 type = 0;
        bool running = false;
    };

    static Uint32 length(float milliseconds) {
        return milliseconds > 0.0f ? Uint32(milliseconds) : SDL_HAPTIC_INFINITY;
    }

    static SDL_HapticDirection steering() {
        SDL_HapticDirection d{};
        d.type = SDL_HAPTIC_STEERING_AXIS;
        return d;
    }

    // Creates the slot's effect, or updates it in place if it has the same
    // type (as the game does every frame), and keeps it running; a timed
    // one (`restart`) starts again with each call, as the game's jolts do.
    void play(int channel, const SDL_HapticEffect& e, bool restart = false) {
        auto it = effects_.find(channel);
        if (it != effects_.end() && it->second.type == e.type) {
            SDL_UpdateHapticEffect(haptic_, it->second.id, &e);
            if (!it->second.running || restart) {
                SDL_RunHapticEffect(haptic_, it->second.id, 1);
                it->second.running = true;
            }
            return;
        }
        if (it != effects_.end()) {
            SDL_DestroyHapticEffect(haptic_, it->second.id);
            effects_.erase(it);
        }
        const int id = SDL_CreateHapticEffect(haptic_, &e);
        if (id < 0) {
            SDL_Log("input: force effect on channel %d failed: %s", channel, SDL_GetError());
            return;
        }
        effects_[channel] = {id, e.type, true};
        SDL_RunHapticEffect(haptic_, id, 1);
    }

    SDL_Haptic* haptic_;
    std::string name_;
    Uint32 features_ = 0;
    std::map<int, Effect> effects_;
};

// SDL's own messages (its GPU backend's refusals and the like) into the
// game's log: on a console that file is all anyone sees.
void SDLCALL forwardSdlLog(void*, int category, SDL_LogPriority priority, const char* message) {
    // The application's own category (our lines through SDL_Log) as they are.
    const std::string body = message ? message : "";
    const std::string text =
        category == SDL_LOG_CATEGORY_APPLICATION ? body : "SDL (" + std::to_string(category) + "): " + body;
    if (priority >= SDL_LOG_PRIORITY_ERROR) {
        core::logError(text);
    } else if (priority >= SDL_LOG_PRIORITY_WARN) {
        core::logWarning(text);
    } else if (category == SDL_LOG_CATEGORY_APPLICATION) {
        core::logInfo(text);
    } else {
        core::logDiagnostic(text);  // SDL's own notes
    }
}

class Sdl3Window final : public Window {
public:
    Sdl3Window(const std::string& title, int width, int height, bool fullscreen) {
#ifdef __vita__
        // The PS Vita starts its GPU slow (41 MHz measured): CPU 444, bus
        // 222, GPU 222 and its crossbar 166 MHz, as homebrew games set them.
        // Only raised, never lowered: an overclocking plugin's higher clocks
        // stay as the player set them.
        if (scePowerGetArmClockFrequency() < 444) scePowerSetArmClockFrequency(444);
        if (scePowerGetBusClockFrequency() < 222) scePowerSetBusClockFrequency(222);
        if (scePowerGetGpuClockFrequency() < 222) scePowerSetGpuClockFrequency(222);
        if (scePowerGetGpuXbarClockFrequency() < 166) scePowerSetGpuXbarClockFrequency(166);
        // The game's thread on the first core, the others elsewhere (core::CoreUse).
        core::placeThisThread(core::CoreUse::Main);
#endif
        SDL_SetLogOutputFunction(forwardSdlLog, nullptr);
        // A phone's accelerometer: a sensor, for tilt steering (Devices::up).
        SDL_InitFlags init = SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_JOYSTICK | SDL_INIT_HAPTIC;
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
        init |= SDL_INIT_SENSOR;
#endif
        if (!SDL_Init(init)) {
            throw std::runtime_error(std::string("SDL_Init failed: ") + SDL_GetError());
        }
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
        int sensors = 0;
        if (SDL_SensorID* ids = SDL_GetSensors(&sensors)) {
            for (int i = 0; i < sensors && !accelerometer_; ++i) {
                if (SDL_GetSensorTypeForID(ids[i]) == SDL_SENSOR_ACCEL) accelerometer_ = SDL_OpenSensor(ids[i]);
            }
            SDL_free(ids);
        }
        SDL_Log("input: %s", accelerometer_ ? "accelerometer (tilt steering)" : "no accelerometer");
#endif
        {
            int touchDevices = 0;
            if (SDL_TouchID* ids = SDL_GetTouchDevices(&touchDevices)) SDL_free(ids);
            devices_.touchscreen = touchDevices > 0;
        }
        SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
        // A phone: always the whole screen (no system bars), held sideways
        // either way round (SDL allows any orientation unless told).
        fullscreen = true;
        SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
#endif
        if (fullscreen) flags |= SDL_WINDOW_FULLSCREEN;  // no mode set: the desktop's, borderless
        window_ = SDL_CreateWindow(title.c_str(), width, height, flags);
        if (!window_) {
            throw std::runtime_error(std::string("SDL_CreateWindow failed: ") + SDL_GetError());
        }
#ifdef __PROSPERO__
        // The shell shows the title's splash (sce_sys/pic1.dds) over its
        // frames until the title dismisses it.
        const int splash = sceSystemServiceHideSplashScreen();
        if (splash != 0) core::logWarning("the PS5's splash not dismissed: " + std::to_string(splash));
#endif
        startTicks_ = SDL_GetTicksNS();
    }

    ~Sdl3Window() override {
        rejoinControllers();  // (the Joy-Cons as they were, for the next program)
        forceFeedback_.reset();
        if (accelerometer_) SDL_CloseSensor(accelerometer_);
        for (auto& [id, pad] : gamepads_) SDL_CloseGamepad(pad);
        for (auto& [id, stick] : joysticks_) SDL_CloseJoystick(stick);
#ifdef SDL_PLATFORM_IOS
        if (SDL_TextInputActive(window_)) SDL_StopTextInput(window_);
        ios_window::beforeDestroy(window_);
#endif
        SDL_DestroyWindow(window_);
#if !defined(SDL_PLATFORM_ANDROID) && !defined(SDL_PLATFORM_IOS)
        SDL_Quit();
#endif
        // A phone keeps SDL to the end (iOS: endProgram quits it). The error
        // screen's window goes before the game's comes (the folder chosen),
        // and SDL quit and set up again within the run hung there: Android's
        // sensor thread never joined (SDL_QuitSensors, seen on the emulator).
    }

    void pollEvents(InputState& input) override {
        input = InputState{};
        if (scriptedHover_) {
            input.hovered = true;
            input.hoverX = scriptedHoverX_, input.hoverY = scriptedHoverY_;
            input.hoverScripted = true;
            scriptedHover_ = false;
        }
        input.wheel = scriptedWheel_;
        scriptedWheel_ = 0.0f;
        bool mouseUsed = false, otherUsed = false;
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
                case SDL_EVENT_QUIT:
                    input.quitRequested = true;
                    break;
                case SDL_EVENT_MOUSE_MOTION:
                    if (e.motion.which != SDL_TOUCH_MOUSEID) {
                        mouseUsed = true;
                        int w = 0, h = 0;
                        if (!input.hoverScripted && !(e.motion.state & (SDL_BUTTON_LMASK | SDL_BUTTON_RMASK)) &&
                            SDL_GetWindowSize(window_, &w, &h) && w > 0 && h > 0) {
                            input.hovered = true;
                            input.hoverX = e.motion.x / float(w), input.hoverY = e.motion.y / float(h);
                        }
                    }
                    if (e.motion.state & SDL_BUTTON_LMASK) {
                        input.dragX += e.motion.xrel;
                        input.dragY += e.motion.yrel;
                        mousePointer(PointerEvent::Kind::Move, e.motion.which, e.motion.x, e.motion.y);
                    }
                    if (e.motion.state & SDL_BUTTON_RMASK) {
                        input.panX += e.motion.xrel;
                        input.panY += e.motion.yrel;
                    }
                    break;
                case SDL_EVENT_MOUSE_WHEEL:
                    input.wheel += e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e.wheel.y : e.wheel.y;
                    mouseUsed = true;
                    break;
                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                case SDL_EVENT_MOUSE_BUTTON_UP:
                    if (e.button.which != SDL_TOUCH_MOUSEID) mouseUsed = true;
                    if (e.button.down && e.button.which != SDL_TOUCH_MOUSEID &&
                        (e.button.button == SDL_BUTTON_RIGHT || e.button.button == SDL_BUTTON_X1))
                        input.mouseBack = true;
                    if (e.button.button == SDL_BUTTON_LEFT) {
                        mousePointer(e.button.down ? PointerEvent::Kind::Down : PointerEvent::Kind::Up, e.button.which,
                                     e.button.x, e.button.y);
                    }
                    break;
                case SDL_EVENT_FINGER_DOWN:
                case SDL_EVENT_FINGER_MOTION:
                case SDL_EVENT_FINGER_UP:
                case SDL_EVENT_FINGER_CANCELED: {
                    // The Vita's rear touchpad (SDL's "Back") is under the
                    // player's fingers holding it: the front screen only.
                    if (const char* panel = SDL_GetTouchDeviceName(e.tfinger.touchID);
                        panel && std::string_view(panel) == "Back")
                        break;
                    if (e.type == SDL_EVENT_FINGER_DOWN) {
                        input.touched = true, otherUsed = true;
                        // The keyboard closed by the player: a tap brings it back.
                        if (textWanted_ && !SDL_ScreenKeyboardShown(window_)) startTextInput();
                    }
                    const PointerEvent::Kind kind = e.type == SDL_EVENT_FINGER_DOWN     ? PointerEvent::Kind::Down
                                                    : e.type == SDL_EVENT_FINGER_MOTION ? PointerEvent::Kind::Move
                                                                                        : PointerEvent::Kind::Up;
                    pointerEvents_.push_back({kind,
                                              {uint64_t(e.tfinger.fingerID), e.tfinger.x, e.tfinger.y},
                                              e.type == SDL_EVENT_FINGER_CANCELED});
                    break;
                }
                case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
                case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
                    otherUsed = true;
                    break;
                case SDL_EVENT_TEXT_INPUT:
                    if (textWanted_ && e.text.text) input.typed += e.text.text;
                    break;
                case SDL_EVENT_KEY_DOWN:
                    // The system's keyboard: its backspace and Enter typed;
                    // its keys (letters come as keys too) not the game's.
                    if (textWanted_ && e.key.scancode != SDL_SCANCODE_AC_BACK && e.key.key != SDLK_ESCAPE) {
                        if (e.key.key == SDLK_BACKSPACE) input.typed += '\b';
                        if ((e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER) && !e.key.repeat)
                            input.typed += '\n';
                        break;
                    }
                    otherUsed = true;
                    // A key pressed this frame counts as down for it, even if
                    // it was let go again before the state is read (a quick
                    // tap between two frames).
                    for (size_t k = 0; k < size_t(Key::Count); ++k) {
                        if (kScancodes[k] == e.key.scancode) tapped_[k] = true;
                    }
                    // Android's Back: Escape, the game's BACK.
                    if (e.key.scancode == SDL_SCANCODE_AC_BACK) tapped_[size_t(Key::Escape)] = true;
                    if (e.key.repeat) break;
                    if (e.key.key == SDLK_ESCAPE || e.key.key == SDLK_AC_BACK) input.keyEscape = true;
                    if (e.key.key == SDLK_RIGHT || e.key.key == SDLK_PAGEDOWN) input.keyNext = true;
                    if (e.key.key == SDLK_LEFT || e.key.key == SDLK_PAGEUP) input.keyPrevious = true;
                    if (e.key.key == SDLK_R) input.keyReset = true;
                    if (e.key.key == SDLK_P) input.keyPaint = true;
                    if (e.key.key == SDLK_F12) input.keyScreenshot = true;
                    if (e.key.key == SDLK_H) input.keyHud = true;
                    if (e.key.key == SDLK_C) input.keyCamera = true;
                    break;
                case SDL_EVENT_GAMEPAD_ADDED:
                    if (SDL_Gamepad* pad = SDL_OpenGamepad(e.gdevice.which)) {
                        gamepads_[e.gdevice.which] = pad;
                        SDL_Log("input: gamepad '%s'", SDL_GetGamepadName(pad));
                    }
                    break;
                case SDL_EVENT_GAMEPAD_REMOVED:
                    if (auto it = gamepads_.find(e.gdevice.which); it != gamepads_.end()) {
                        SDL_CloseGamepad(it->second);
                        gamepads_.erase(it);
                    }
                    break;
                case SDL_EVENT_JOYSTICK_ADDED:
                    // Gamepads also arrive as joysticks; read those as gamepads only.
                    if (!SDL_IsGamepad(e.jdevice.which)) {
                        if (SDL_Joystick* stick = SDL_OpenJoystick(e.jdevice.which)) {
                            joysticks_[e.jdevice.which] = stick;
                            if (!forceFeedback_ && SDL_IsJoystickHaptic(stick)) {
                                if (SDL_Haptic* haptic = SDL_OpenHapticFromJoystick(stick)) {
                                    forceFeedback_ =
                                        std::make_unique<SdlForceFeedback>(haptic, SDL_GetJoystickName(stick));
                                    forceFeedbackOwner_ = e.jdevice.which;
                                    SDL_Log("input: force feedback on '%s'", SDL_GetJoystickName(stick));
                                }
                            }
                            SDL_Log("input: joystick '%s' (%d axes, %d buttons)", SDL_GetJoystickName(stick),
                                    SDL_GetNumJoystickAxes(stick), SDL_GetNumJoystickButtons(stick));
                        }
                    }
                    break;
                case SDL_EVENT_JOYSTICK_REMOVED:
                    if (auto it = joysticks_.find(e.jdevice.which); it != joysticks_.end()) {
                        if (forceFeedback_ && forceFeedbackOwner_ == e.jdevice.which) forceFeedback_.reset();
                        SDL_CloseJoystick(it->second);
                        joysticks_.erase(it);
                    }
                    break;
                default:
                    break;
            }
        }
        // The cursor: hidden in races; in the menus shown while the mouse
        // is used, hidden once a key, a pad or a finger is.
        if (mouseUsed && !otherUsed) cursorWanted_ = true;
        if (otherUsed) cursorWanted_ = false;
        const bool show = cursorWanted_ && !cursorInRace_;
        if (show != cursorShown_) {
            if (show) SDL_ShowCursor();
            else SDL_HideCursor();
            cursorShown_ = show;
        }
        refreshDevices();
    }

    const Devices& devices() const override { return devices_; }

    ForceFeedback* forceFeedback() override { return forceFeedback_.get(); }

#ifdef __SWITCH__
    bool arrangeControllers(int players) override {
        arranged_ = true;
        return switch_pads::arrange(players);
    }
    void rejoinControllers() override {
        if (arranged_) switch_pads::rejoin();
        arranged_ = false;
    }
#endif

    std::string settingsFolder() const override { return platform::settingsFolder(); }
    void pixelSize(int& width, int& height) const override {
        if (!SDL_GetWindowSizeInPixels(window_, &width, &height)) width = height = 0;
    }
    void setIcon(int width, int height, const uint8_t* rgba) override {
        SDL_Surface* surface =
            SDL_CreateSurfaceFrom(width, height, SDL_PIXELFORMAT_RGBA32, const_cast<uint8_t*>(rgba), width * 4);
        if (!surface) return;
        SDL_SetWindowIcon(window_, surface);
        SDL_DestroySurface(surface);
    }
    void setDisplay(int width, int height, bool fullscreen) override {
        SDL_SetWindowFullscreen(window_, fullscreen);
        if (!fullscreen) SDL_SetWindowSize(window_, width, height);
        SDL_SyncWindow(window_);
    }

    void rumble(size_t index, float low, float high, uint32_t milliseconds) override {
        // The virtual pad (first while a script uses it) has no motors.
        if (scriptedPadUsed_) {
            if (index == 0) return;
            --index;
        }
        if (index >= padOrder_.size()) return;
        auto motor = [](float v) { return Uint16(std::clamp(v, 0.0f, 1.0f) * 65535.0f); };
        SDL_RumbleGamepad(padOrder_[index], motor(low), motor(high), milliseconds);
    }

    double timeSeconds() const override { return double(SDL_GetTicksNS() - startTicks_) / 1e9; }

    void* nativeHandle() const override { return window_; }

    void scriptKey(Key key, bool down) override {
        if (size_t(key) < scripted_.size()) scripted_[size_t(key)] = down;
    }
    void scriptPadButton(GamepadButton button, bool down) override {
        scriptedPadUsed_ = true;
        if (size_t(button) < scriptedPad_.buttons.size()) scriptedPad_.buttons[size_t(button)] = down;
    }
    void scriptPadAxis(GamepadAxis axis, float value) override {
        scriptedPadUsed_ = true;
        if (size_t(axis) < scriptedPad_.axes.size()) scriptedPad_.axes[size_t(axis)] = value;
    }
    void scriptPadConnected(bool connected) override {
        scriptedPadUsed_ = connected;
        if (!connected) scriptedPad_.buttons = {}, scriptedPad_.axes = {};
    }
    void scriptPointer(PointerEvent::Kind kind, float x, float y) override {
        pointerEvents_.push_back({kind, {kScriptedPointer, x, y}});
    }
    void scriptHover(float x, float y) override {
        scriptedHover_ = true;
        scriptedHoverX_ = x, scriptedHoverY_ = y;
    }
    void scriptWheel(float notches) override { scriptedWheel_ += notches; }
    void setCursorInRace(bool inRace) override { cursorInRace_ = inRace; }

    // Phones only. The consoles keep the game's own grid: the Vita's (SDL's
    // ImeDialog) never showed, as vitaGL draws a system dialog only when
    // the frame is presented for one (vglSwapBuffers(GL_TRUE)), and the
    // field waited for it, the grid dead (2026-12-20); the Switch 2's is
    // untried.
    bool hasScreenKeyboard() const override {
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
        return SDL_HasScreenKeyboardSupport();
#else
        return false;
#endif
    }
    void setTextInput(bool wanted, bool password, const std::array<float, 4>& area) override {
        // Shown once the text's place is known (the screen has drawn), so the
        // system keeps it in view from the start. (Hidden and shown again in
        // one frame, Android's own thread may hide it last.)
        if (wanted && area[2] <= 0.0f) wanted = textWanted_;
        if (wanted && area[2] > 0.0f && area != textArea_) {
            textArea_ = area;
            placeTextArea();
        }
        if (wanted == textWanted_ && password == textPassword_) return;
        textWanted_ = wanted, textPassword_ = password;
        if (wanted) {
            startTextInput();
        } else {
            SDL_StopTextInput(window_);
        }
    }

private:
    // Where the text shows, for the system to keep it in view (Android pans
    // the screen up over its keyboard to it).
    void placeTextArea() {
        int w = 0, h = 0;
        if (textArea_[2] <= 0.0f || !SDL_GetWindowSize(window_, &w, &h)) return;
        const SDL_Rect rect{int(textArea_[0] * float(w)), int(textArea_[1] * float(h)), int(textArea_[2] * float(w)),
                            int(textArea_[3] * float(h))};
        SDL_SetTextInputArea(window_, &rect, 0);
    }

    // The system's keyboard up: a name or a password, no corrections (the
    // game takes letters and digits as typed).
    void startTextInput() {
        const SDL_PropertiesID props = SDL_CreateProperties();
        SDL_SetNumberProperty(props, SDL_PROP_TEXTINPUT_TYPE_NUMBER,
                              textPassword_ ? SDL_TEXTINPUT_TYPE_TEXT_PASSWORD_HIDDEN : SDL_TEXTINPUT_TYPE_TEXT_NAME);
        SDL_SetNumberProperty(props, SDL_PROP_TEXTINPUT_CAPITALIZATION_NUMBER, SDL_CAPITALIZE_NONE);
        SDL_SetBooleanProperty(props, SDL_PROP_TEXTINPUT_AUTOCORRECT_BOOLEAN, false);
        if (SDL_TextInputActive(window_)) SDL_StopTextInput(window_);  // (shown again with these)
        SDL_StartTextInputWithProperties(window_, props);
        SDL_DestroyProperties(props);
    }

    static constexpr uint64_t kScriptedPointer = Pointer::kMouse - 1;

    // The mouse's left button as a finger: at x, y (pixels of the window).
    // Not the mouse SDL makes of a finger (the finger is there already).
    void mousePointer(PointerEvent::Kind kind, SDL_MouseID which, float x, float y) {
        if (which == SDL_TOUCH_MOUSEID) return;
        int w = 0, h = 0;
        if (!SDL_GetWindowSize(window_, &w, &h) || w <= 0 || h <= 0) return;
        pointerEvents_.push_back({kind, {Pointer::kMouse, x / float(w), y / float(h)}});
    }

    std::vector<PointerEvent> pointerEvents_;                              // since the devices were last refreshed
    bool scriptedHover_ = false;
    float scriptedHoverX_ = 0, scriptedHoverY_ = 0, scriptedWheel_ = 0;
    bool cursorWanted_ = true, cursorShown_ = true, cursorInRace_ = false;
    bool textWanted_ = false, textPassword_ = false;                       // setTextInput's
    std::array<float, 4> textArea_{};                                      // ... its area (fractions of the window)
    std::array<bool, size_t(Key::Count)> tapped_{};                        // keys pressed since the state was last read
    std::array<bool, size_t(Key::Count)> scripted_{};                      // held by scriptKey
    Gamepad scriptedPad_{"scripted pad", GamepadFamily::Letters, {}, {}};  // scriptPadButton / scriptPadAxis
    bool scriptedPadUsed_ = false;
#ifdef __SWITCH__
    bool arranged_ = false;  // arrangeControllers changed them
#endif

    void refreshDevices() {
        const bool* keys = SDL_GetKeyboardState(nullptr);
        for (size_t k = 0; k < size_t(Key::Count); ++k)
            devices_.keys[k] = keys[kScancodes[k]] || tapped_[k] || scripted_[k];
        devices_.keys[size_t(Key::Escape)] = devices_.keys[size_t(Key::Escape)] || keys[SDL_SCANCODE_AC_BACK];
        tapped_ = {};
        devices_.keyboard = SDL_HasKeyboard();

        // The pointers: this frame's events, and those down after them.
        devices_.pointerEvents = std::move(pointerEvents_);
        pointerEvents_.clear();
        for (const PointerEvent& ev : devices_.pointerEvents) {
            auto& down = devices_.pointers;
            const auto it = std::find_if(down.begin(), down.end(), [&](const Pointer& p) { return p.id == ev.at.id; });
            if (ev.kind == PointerEvent::Kind::Up) {
                if (it != down.end()) down.erase(it);
            } else if (it != down.end()) {
                *it = ev.at;
            } else if (ev.kind == PointerEvent::Kind::Down) {
                down.push_back(ev.at);
            }
        }

        devices_.gamepads.clear();
        padOrder_.clear();
#ifdef __SWITCH__
        // sdl3-nx lists all eight of the Switch's pads: those with a
        // controller attached only.
        switch_pads::logChanges();
        devices_.controllersSplittable = switch_pads::pairSplittable();
#endif
        for (auto& [id, pad] : gamepads_) {
#ifdef __SWITCH__
            if (!switch_pads::attached(int(id) - 1)) continue;
#endif
            padOrder_.push_back(pad);
            Gamepad g;
            const char* name = SDL_GetGamepadName(pad);
            g.name = name ? name : "";
            switch (SDL_GetGamepadType(pad)) {
                case SDL_GAMEPAD_TYPE_XBOX360:
                case SDL_GAMEPAD_TYPE_XBOXONE:
                    g.family = GamepadFamily::Letters;
                    break;
                case SDL_GAMEPAD_TYPE_PS3:
                case SDL_GAMEPAD_TYPE_PS4:
                case SDL_GAMEPAD_TYPE_PS5:
                    g.family = GamepadFamily::Shapes;
                    break;
                case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
                case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
                case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
                case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
                    g.family = GamepadFamily::LettersMirrored;
                    break;
                default:
#ifdef __vita__
                    // The Vita's own controls, which SDL names ("PSVita
                    // Controller") but gives no type: a PlayStation pad, as
                    // any pad on a PlayStation is.
                    g.family = GamepadFamily::Shapes;
#else
                    g.family = GamepadFamily::Other;
#endif
                    break;
            }
            for (size_t a = 0; a < size_t(GamepadAxis::Count); ++a) {
                float v = normalise(SDL_GetGamepadAxis(pad, kGamepadAxes[a]));
                // SDL's stick y grows downwards; the game's grows upwards.
                if (a == size_t(GamepadAxis::LeftY) || a == size_t(GamepadAxis::RightY)) v = -v;
                g.axes[a] = v;
            }
            for (size_t b = 0; b < size_t(GamepadButton::Count); ++b) {
                g.buttons[b] = SDL_GetGamepadButton(pad, kGamepadButtons[b]);
            }
#ifdef __SWITCH__
            g.sideways = switch_pads::sideways(int(id) - 1);
#endif
            devices_.gamepads.push_back(std::move(g));
        }
        // A script's virtual pad is player 1, ahead of any real pad connected.
        if (scriptedPadUsed_) devices_.gamepads.insert(devices_.gamepads.begin(), scriptedPad_);

        devices_.joysticks.clear();
        for (auto& [id, stick] : joysticks_) {
            Joystick j;
            const char* name = SDL_GetJoystickName(stick);
            j.name = name ? name : "";
            for (int a = 0; a < SDL_GetNumJoystickAxes(stick); ++a)
                j.axes.push_back(normalise(SDL_GetJoystickAxis(stick, a)));
            for (int b = 0; b < SDL_GetNumJoystickButtons(stick); ++b)
                j.buttons.push_back(SDL_GetJoystickButton(stick, b));
            devices_.joysticks.push_back(std::move(j));
        }

        // The safe area (a phone's cutout, its rounded corners).
        {
            int w = 0, h = 0;
            SDL_Rect safe{};
            if (SDL_GetWindowSize(window_, &w, &h) && w > 0 && h > 0 && SDL_GetWindowSafeArea(window_, &safe)) {
                devices_.safeInsets[0] = float(safe.x) / float(w);
                devices_.safeInsets[1] = float(safe.y) / float(h);
                devices_.safeInsets[2] = float(w - safe.x - safe.w) / float(w);
                devices_.safeInsets[3] = float(h - safe.y - safe.h) / float(h);
            }
        }
        // The accelerometer: SDL's axes are the device's own (x right, y up,
        // z out of the screen, held in its natural orientation), the way up
        // reading +g; turned here to the screen's as the display is held.
        devices_.tilt = false;
        float a[3] = {};
        if (accelerometer_ && SDL_GetSensorData(accelerometer_, a, 3)) {
            const float g = SDL_STANDARD_GRAVITY;
            float x = a[0] / g, y = a[1] / g;
            switch (SDL_GetCurrentDisplayOrientation(SDL_GetDisplayForWindow(window_))) {
                case SDL_ORIENTATION_LANDSCAPE:  // the natural right side up
                    x = -a[1] / g, y = a[0] / g;
                    break;
                case SDL_ORIENTATION_LANDSCAPE_FLIPPED:  // the natural left side up
                    x = a[1] / g, y = -a[0] / g;
                    break;
                case SDL_ORIENTATION_PORTRAIT_FLIPPED:
                    x = -a[0] / g, y = -a[1] / g;
                    break;
                default:
                    break;
            }
            devices_.tilt = true;
            devices_.up[0] = x, devices_.up[1] = y, devices_.up[2] = a[2] / g;
        }
    }

    SDL_Sensor* accelerometer_ = nullptr;  // a phone's (tilt steering)

    SDL_Window* window_ = nullptr;
    Uint64 startTicks_ = 0;
    std::map<SDL_JoystickID, SDL_Gamepad*> gamepads_;
    std::vector<SDL_Gamepad*> padOrder_;  // gamepads in devices_.gamepads order
    std::unique_ptr<SdlForceFeedback> forceFeedback_;
    SDL_JoystickID forceFeedbackOwner_ = 0;
    std::map<SDL_JoystickID, SDL_Joystick*> joysticks_;
    Devices devices_;
};

} // namespace

bool desktopSize(int& width, int& height) {
    const SDL_DisplayMode* mode = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay());
    if (!mode) return false;
    width = mode->w;
    height = mode->h;
    return true;
}

bool displayChangeable() {
#if defined(__vita__) || defined(__SWITCH__) || defined(__PROSPERO__) || defined(__ORBIS__) || \
    defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
    return false;
#else
    return true;
#endif
}

#ifdef __PROSPERO__
// Where the game files and Engstrom's own files live on PS5. Installed as a
// package, Engstrom runs in an app sandbox that does not see /data; a small
// loader payload pushed at launch grafts the real /data/engstrom into the
// sandbox at this same path (docs/port/ps5.md, "Reading the game files").
// Graft it somewhere else by changing this one constant.
constexpr const char* kPs5DataDir = "/data/engstrom";
#endif

std::string defaultSettingsFolder() {
#ifdef __PROSPERO__
    // The PS5 (homebrew): beside the game files, outside the title's folder,
    // so reinstalling or updating Engstrom keeps them.
    SDL_CreateDirectory(kPs5DataDir);
    return std::string(kPs5DataDir) + "/";
#elif defined(__SWITCH__)
    // The Switch 2 (homebrew): a folder of its own on the SD card, beside
    // the NRO's usual place.
    SDL_CreateDirectory("sdmc:/switch/engstrom");
    return "sdmc:/switch/engstrom/";
#elif defined(__vita__)
    // The Vita (homebrew): ux0:data, where homebrew keeps its files.
    SDL_CreateDirectory("ux0:data/Engstrom");
    return "ux0:data/Engstrom/";
#elif defined(SDL_PLATFORM_ANDROID)
    // Android: the app's external files folder, beside the game's files.
    return android_files::userFolder();
#elif defined(SDL_PLATFORM_IOS)
    // iOS: the app's Documents folder, which the Files app shows (On My
    // iPhone / iPad > Engstrom: UIFileSharingEnabled), beside the game's
    // files (docs/port/ios.md).
    const char* path = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS);  // owned by SDL
    return path ? std::string(path) : std::string();
#else
    // No organisation folder: %APPDATA%\Engstrom\ on Windows,
    // ~/.local/share/Engstrom/ on Linux (XDG_DATA_HOME),
    // ~/Library/Application Support/Engstrom/ on macOS.
    char* path = SDL_GetPrefPath("", "Engstrom");
    if (!path) return {};
    std::string folder = path;
    SDL_free(path);
    return folder;
#endif
}

std::string executableFolder() {
#ifdef SDL_PLATFORM_ANDROID
    // Android: config/ and data/ copied out of the APK.
    return android_files::programFolder();
#endif
    const char* path = SDL_GetBasePath();  // owned by SDL
    return path ? std::string(path) : std::string();
}

std::string memoryNote() {
#ifdef __PROSPERO__
    size_t free = 0;
    if (sceKernelAvailableFlexibleMemorySize(&free) != 0) return {};
    return "flexible memory free " + std::to_string(free >> 20) + " MiB";
#elif defined(__vita__)
    // Outside the C heap (a block of its own, taken at start): the kernel's
    // main memory (thread stacks, GXM), CDRAM (video memory) and the
    // physically contiguous pool.
    SceKernelFreeMemorySizeInfo info{};
    info.size = sizeof info;
    if (sceKernelGetFreeMemorySize(&info) < 0) return {};
    const struct mallinfo heap = mallinfo();  // uordblks: the bytes in use
    return "heap " + std::to_string(size_t(heap.uordblks) >> 20) + " of " + std::to_string(kHeapSize >> 20) +
           " MiB in use; free: main " + std::to_string(info.size_user >> 20) + " MiB, cdram " +
           std::to_string(info.size_cdram >> 20) + " MiB, phycont " + std::to_string(info.size_phycont >> 20) + " MiB";
#else
    return {};
#endif
}

std::vector<std::string> preferredLanguages() {
    std::vector<std::string> out;
    int count = 0;
    if (SDL_Locale** locales = SDL_GetPreferredLocales(&count)) {
        for (int i = 0; i < count; ++i) {
            if (locales[i] && locales[i]->language) out.push_back(locales[i]->language);
        }
        SDL_free(locales);
    }
    return out;
}

bool hasCommandLine() {
    // (SDL counts Android as Linux too.)
#if (defined(_WIN32) || defined(SDL_PLATFORM_LINUX) || defined(SDL_PLATFORM_MACOS)) && !defined(SDL_PLATFORM_ANDROID)
    return true;
#else
    return false;
#endif
}

bool canPickGameFolder() {
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS) || defined(SDL_PLATFORM_MACOS)
    return true;
#else
    return false;
#endif
}

std::string pickedGameFolder(bool& readable) {
    readable = true;
#ifdef SDL_PLATFORM_ANDROID
    return android_picked::folder(readable);
#elif defined(SDL_PLATFORM_IOS)
    return ios_picked::folder(readable);
#elif defined(SDL_PLATFORM_MACOS)
    return macos_picked::folder(readable);
#else
    return {};
#endif
}

void pickGameFolder() {
#ifdef SDL_PLATFORM_ANDROID
    android_picked::pick();
#elif defined(SDL_PLATFORM_IOS)
    ios_picked::pick();
#elif defined(SDL_PLATFORM_MACOS)
    macos_picked::pick();
#endif
}

void forgetPickedGameFolder() {
#ifdef SDL_PLATFORM_MACOS
    macos_picked::forget();
#endif
}

int endProgram(int code) {
#if defined(SDL_PLATFORM_IOS)
    SDL_Quit();
    std::exit(code);
#else
    return code;
#endif
}

void waitForFolderPick(float seconds) {
#if defined(SDL_PLATFORM_IOS)
    ios_picked::runFor(seconds);
#else
    SDL_DelayNS(Uint64(double(seconds) * 1e9));
#endif
}

FolderPick folderPickState() {
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS) || defined(SDL_PLATFORM_MACOS)
#if defined(SDL_PLATFORM_ANDROID)
    const int state = android_picked::pickState();
#elif defined(SDL_PLATFORM_IOS)
    const int state = ios_picked::pickState();
#else
    const int state = macos_picked::pickState();
#endif
    switch (state) {
        case 1:
            return FolderPick::Chosen;
        case 2:
            return FolderPick::Cancelled;
        default:
            return FolderPick::Open;
    }
#else
    return FolderPick::Cancelled;
#endif
}

std::vector<std::string> gameFolderHints() {
#ifdef __PROSPERO__
    // The PS5: /data/engstrom itself (the user's folder; the game's files
    // and Engstrom's share no names), then the first USB drives' engstrom
    // folders. (The title's own folder is tried before these.)
    return {kPs5DataDir, "/mnt/usb0/engstrom", "/mnt/usb1/engstrom"};
#elif defined(__SWITCH__)
    // The Switch 2: the user's folder itself, then a top-level one.
    return {"sdmc:/switch/engstrom", "sdmc:/engstrom"};
#elif defined(__vita__)
    // The Vita: the user's folder itself, then the other memory devices'.
    return {"ux0:data/Engstrom", "uma0:data/Engstrom", "imc0:data/Engstrom"};
#elif defined(SDL_PLATFORM_ANDROID)
    // Android: the app's external files folder (the settings' too).
    return {android_files::userFolder()};
#elif defined(SDL_PLATFORM_IOS)
    // iOS: the app's Documents folder itself, or a Juiced folder in it
    // (a folder copied over whole).
    const std::string documents = defaultSettingsFolder();
    if (documents.empty()) return {};
    return {documents, documents + "Juiced"};
#else
    return {};
#endif
}

std::string gameFolderShown() {
#ifdef SDL_PLATFORM_IOS
    return "Files > On My iPhone (iPad) > Engstrom";
#else
    const std::vector<std::string> hints = gameFolderHints();
    return hints.empty() ? std::string() : hints.front();
#endif
}

std::unique_ptr<Window> createWindow(const std::string& title, int width, int height, bool fullscreen) {
    return std::make_unique<Sdl3Window>(title, width, height, fullscreen);
}

} // namespace platform
