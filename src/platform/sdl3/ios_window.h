// A window of SDL's on iOS let go cleanly (docs/port/ios.md, "Windows").
// Only built for iOS.
#pragma once

struct SDL_Window;

namespace platform::ios_window {

// Before SDL_DestroyWindow: its view controller hears no more of the system's
// keyboard (iOS may keep the controller after the window has gone, and a
// keyboard notification then read the SDL window freed: a crash).
void beforeDestroy(SDL_Window* window);

} // namespace platform::ios_window
