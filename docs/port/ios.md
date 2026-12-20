# iOS and iPadOS

Engstrom on iPhone and iPad is the same game in SDL3's iOS shell: SDL's app
delegate calls the game's `main` (`SDL_main.h`, src/apps/engstrom/main.cpp),
and SDL_gpu draws with Metal. The touch controls are Android's
(docs/port/touch.md): menus by tapping, the race keys, tilt steering by the
accelerometer; pads through Apple's Game Controller framework.

Status: started 2026-12-14, written on Windows; CI's macOS job builds it
after macOS (allowed to fail). It runs in the simulator (2026-12-16; below,
"Trying it on a Mac") and on an iPhone (2026-12-17, CI's IPA sideloaded):
the game's files copied into On My iPhone > Engstrom with the Files app is
all it takes. In releases since 0.2.3 (the IPA on its own,
`engstrom-<version>-ios.ipa`).

## What it needs

- An iPhone or iPad on iOS / iPadOS 15 or later (SDL_gpu's Metal backend
  needs iOS 13 and an A9 GPU; 15 is the port's floor).
- Your own copy of Juiced: the game's files are copied into the app's
  folder.

## How it is built

On a Mac with Xcode (the iOS SDK), Ninja and CMake:

```sh
CC="xcrun -sdk iphoneos clang -target arm64-apple-ios15.0" \
  FFMPEG_CONFIGURE_EXTRA="--target-os=darwin --arch=aarch64 --enable-cross-compile" \
  sh tools/build_ffmpeg.sh          # FFmpeg into build/deps/ffmpeg-ios-arm64
cmake --preset ios-arm64-release
cmake --build --preset ios-arm64-release
```

The preset (`CMakePresets.json`) sets `CMAKE_SYSTEM_NAME` iOS, the
`iphoneos` SDK, arm64 and iOS 15; its build preset builds the game alone
(`engstrom` and its `config/` and `data/`). The app bundle is
`build/ios-arm64-release/src/apps/engstrom/Engstrom.app`, flat as iOS
wants: the executable, `Info.plist`, the icons, `config/` and `data/` at
its top (SDL's base path is the bundle).

- `cmake/ios/Info.plist.in`: the bundle ID `com.fthdgn.engstrom` (as
  Android's application ID), iPhone and iPad, landscape both ways, full
  screen without a status bar (an empty `UILaunchScreen`, no storyboard),
  Metal required, pads, and the Documents folder shared with the Files
  app.
- `cmake/ios/AppIcon*.png`: the icon at iPhone's and iPad's sizes, square
  and opaque (the system rounds it), made by `tools/make_branding.py`.

CI builds the same in the macOS job (`.github/workflows/desktop.yml`, after
macOS's own targets: macOS arm64 runners are scarce, and a job of its own
waited for one until GitHub gave up, 2026-12-16), packs the bundle as an IPA (`Payload/Engstrom.app`, zipped), signs
it ad hoc and uploads it as `engstrom-<version>-ios`.

### Trying it on a Mac: the simulator

The `ios-simulator-arm64` preset builds the same app for the iOS
simulator on Apple silicon, without movies (no FFmpeg). SDL_gpu runs there
only with `cmake/sdl3/metal-ios-simulator.patch` (building.md), and the
simulator's GPU is the Mac's, so what it draws says little of a device's.

```sh
cmake --preset ios-simulator-arm64
cmake --build --preset ios-simulator-arm64
xcrun simctl boot "iPad Air 11-inch (M3)"          # any iPhone or iPad
# the device's window: Xcode 27's DeviceHub.app (in Xcode.app/Contents/
# Applications; the Simulator app before it), else headless: screenshots only
xcrun simctl install booted build/ios-simulator-arm64/src/apps/engstrom/Engstrom.app
xcrun simctl launch --console-pty booted com.fthdgn.engstrom
```

Folders for the picker go in the Files app's On My iPad (iPhone): the
`File Provider Storage` folder of the `group.com.apple.FileProvider.LocalStorage`
container (`xcrun simctl get_app_container booted com.apple.DocumentsApp
groups`); a copy of the game there (`cp -cR`, an APFS clone) is chosen as
on a device. `simctl` cannot tap: to drive a device from a script, a
small XCUITest runner aimed at `com.fthdgn.engstrom` by bundle ID can tap
the game, the folder picker and the system keyboard's keys (by their
labels). The simulator does not hold an app to its sandbox as a device
does, so a folder read there proves the picker's flow, not the
security-scoped access (a device's to show). The log is `engstrom.log` in the app's Documents
(`xcrun simctl get_app_container booted com.fthdgn.engstrom data`).

## Installing

The IPA is not signed for a device: an installer signs it with your Apple
ID as it installs (AltStore, SideStore, Sideloadly). With a free Apple ID
the app runs for 7 days before it has to be signed again; a paid developer
account gives a year. The App Store and TestFlight need a paid account,
and whether the App Store's terms fit the GPL is OPEN (a known conflict):
undecided.

## Where the files go

The app's Documents folder, which the Files app shows as On My iPhone (or
iPad) > Engstrom, and a Mac's Finder when the device is connected:

- the game's files: copied into that folder itself, or a `Juiced` folder
  in it (`platform::gameFolderHints`);
- Engstrom's own (settings, controls, the log, profile copies): the same
  folder (`platform::defaultSettingsFolder`), as on Android.

When the game's files are not found, the error screen names the Files
app's place (`platform::gameFolderShown`) and offers to choose a folder.

## Quitting

QUIT (and an error screen's quit) closes the app, back to the home screen,
as on the other systems (the player's choice, 2026-12-17; Apple's own apps
never quit themselves). SDL3 keeps an iOS app running after `main` returns,
which left a black screen, so Engstrom ends the process itself there
(`platform::endProgram`).

## Choosing a folder

Instead of copying, the player can choose the Juiced folder wherever the
Files app reaches it: on the device, a USB drive or card reader, iCloud
Drive, a network share. SDL3 has no folder dialog on iOS, so
`src/platform/sdl3/ios_picked_folder.mm` opens UIKit's
`UIDocumentPickerViewController` for folders (`UTTypeFolder`) over the
game, from the error screen (a tap or a button, as on Android).

- iOS grants the app the folder as a security-scoped URL: while Engstrom
  accesses it (all its life), the folder is read by path like any other,
  so `core::storage` needs nothing of its own (Android's picker needs a
  served tree, `/@picked/`).
- The grant is kept as bookmark data in `picked-folder.bookmark` in
  Engstrom's private folder (Library/Application Support/Engstrom/, not
  the shared Documents) and opened again at the next start; tried first, as
  on Android. A bookmark gone stale (the folder moved) is written again; one
  that no longer opens is "no access" on the error screen.
- iCloud Drive keeps files not downloaded yet as placeholders
  (`.<name>.icloud`): opening the folder asks iCloud for all of them, and
  until they are down the game's check lists what is missing (start again
  once they are). Copying to the device stays the surest way.

## Windows

The error screen's window is destroyed and the game's made when the
folder has been chosen, SDL kept up between them. UIKit may keep the first
window's view controller alive after SDL lets it go, and SDL's controller
observes the keyboard's notifications till it is freed, reading its SDL
window in them: the game's window taking the keyboard focus then crashed
the app on the iPhone (an `uiwindow` sent to freed memory, 2026-12-20).
Before a window is destroyed, `platform::ios_window::beforeDestroy`
(`src/platform/sdl3/ios_window.mm`) ends any typing in it and removes its
controller's observers, as the controller's own dealloc would.

## Open

- The folder picker on a device: on the iPhone (2026-12-17) it came up
  black, at most its Recent sidebar drawn and nothing answering, while the
  error screen slept between its polls; it now runs the app's run loop
  instead (`platform::waitForFolderPick`). On an iPhone 17 Pro
  (2026-12-20, a development build signed with a Personal Team) it
  answered and chose the folder, and the game started from it (below,
  "Windows"); a picker still black now and then in that session's first
  tries was not seen again.
- `platform::gameFolderShown` is English: into `data/error-screen.toml`
  with the other texts.
- The first run on a device. In the simulator (2026-12-20, iPhone 17,
  iOS 27.2) the whole first run works: the picker (Browse > On My iPhone >
  Juiced > Open, or Cancel and a tap opens it again), the game straight
  after, the folder remembered at the next start, and a driver's name
  typed with the system keyboard (letters, backspace, its Return as DONE).
- DXT (BC) textures: Metal samples them only where the GPU has
  `supportsBCTextureCompression`, which the simulator's lacks (it aborted
  at the name screen, the first DXT texture) and iPhones may too; the
  SDL_gpu device asks and decodes them to RGBA8 as they load there
  (`gfx/block_decode.h`): 8 times a DXT1 texture's memory, 4 times a
  DXT3/5's. Seen to work in the simulator through the menus and the
  attract demo's race (its environment maps too).
- The race's touch keys and the safe area (the notch, the home bar).
- Releases: the IPA in the release once it has run on a device.
- Pausing when the app goes to the background (SDL's events), and Back
  (iOS has none: the menus' on-screen BACK).
