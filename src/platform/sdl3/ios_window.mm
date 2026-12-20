// ios_window.h. SDL's view controller observes the keyboard's notifications
// till it is freed, and reads its SDL window in them; destroying the window
// lets go of the controller, but UIKit may hold it on (seen on an iPhone,
// 2026-12-20: the error screen's window gone, the game's taking the keyboard
// focus, and iOS's notification reached the old controller). Its observers
// are removed here first, as its own dealloc would.

#import <UIKit/UIKit.h>

#include "ios_window.h"

#include <SDL3/SDL.h>

namespace platform::ios_window {

void beforeDestroy(SDL_Window* window) {
    @autoreleasepool {
        UIWindow* uiwindow = (__bridge UIWindow*)SDL_GetPointerProperty(
            SDL_GetWindowProperties(window), SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, nullptr);
        if (!uiwindow) return;
        [uiwindow endEditing:YES];  // (SDL's text field, were it typing)
        if (UIViewController* controller = uiwindow.rootViewController) {
            [[NSNotificationCenter defaultCenter] removeObserver:controller];
        }
    }
}

} // namespace platform::ios_window
