#include "input/split_seats.h"

namespace input {

namespace {

bool twoDevices(const platform::Devices& devices) {
    return (devices.keyboard ? 1u : 0u) + devices.gamepads.size() >= 2;
}

} // namespace

bool splitScreenPossible(const platform::Devices& devices) {
    return twoDevices(devices) || devices.controllersSplittable;
}

int splitClaim(const platform::Devices& devices) {
    if (!twoDevices(devices)) return -1;                        // (a pair not split yet: still one player's)
    const size_t first = devices.gamepads.size() >= 2 ? 1 : 0;  // the first pad is player 1's when there are two
    for (size_t i = first; i < devices.gamepads.size(); ++i) {
        if (devices.gamepads[i].buttons[size_t(platform::GamepadButton::Start)]) return int(i);
    }
    return -1;
}

std::pair<Seat, Seat> splitSeats(const platform::Devices& devices, int pad) {
    Seat first;  // the keyboard, the wheels, the first pad
    if (pad == 0 || devices.gamepads.empty()) first.gamepad = -1;
    return {first, Seat{false, pad, false}};
}

} // namespace input
