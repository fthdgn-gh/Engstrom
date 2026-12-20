# Android

Engstrom on Android is the same game in SDL's Android shell: SDL's Java
activity, and the game built by the NDK as the native library it loads.
In progress: on the emulator (Android 15, x86_64) and a Galaxy Z Flip7 it
reaches the front end with movies and sound, sideways and full screen. The
menus answer taps (docs/port/touch.md); races need a pad until the touch
keys come.

## How it is built

The Android project is `android/` (Gradle), on SDL's `android-project` at
the SDL version `cmake/Dependencies.cmake` fetches (3.4.22): the Android
Gradle Plugin 8.9.1, Gradle 8.12 (the wrapper checks the download's
SHA-256), compile and target SDK 35, NDK 28.2.13676358, CMake 3.31.5.
The minimum is Android 8 (SDK 26). The application ID is
`com.fthdgn.engstrom`.

What it needs, once:

- the Android SDK command-line tools, then with their `sdkmanager`:
  `platform-tools`, `platforms;android-35`, `build-tools;35.0.0`,
  `ndk;28.2.13676358`, `cmake;3.31.5` (and for the emulator `emulator`,
  `system-images;android-35;google_apis;x86_64`);
- a JDK that Gradle 8.12 runs on: 17 to 23 (21 is used here; a newer
  system JDK is too new for it), named by `JAVA_HOME` for the build;
- `android/local.properties` with `sdk.dir=` the SDK's folder (not
  committed).

Then, in `android/`: `gradlew assembleDebug` (the APK in
`app/build/outputs/apk/debug/`), or `gradlew installDebug` with a phone or
the emulator attached.

CI (`.github/workflows/build.yml`, the `android` job) does the same on
Ubuntu with JDK 21. With the release key in the repository's secrets it
builds the release APK signed with it (`gradlew assembleRelease`) and
uploads it as `engstrom-<version>-android`, which releases carry (the
APK on its own too, since 0.2.3);
without them (pull requests, forks) the debug APK as
`engstrom-<version>-android-debug`, which releases leave out.

### Signing

Android installs an update only over an APK signed with the same key, so
every release is signed with one key, kept forever and never in the
repository. `android/app/build.gradle` reads it from the environment:
`ENGSTROM_ANDROID_KEYSTORE` (the keystore file), `..._KEYSTORE_PASSWORD`,
`ENGSTROM_ANDROID_KEY_ALIAS`, `ENGSTROM_ANDROID_KEY_PASSWORD`; without
them the release APK is left unsigned. CI's secrets: `ANDROID_KEYSTORE`
(the keystore in base64), `ANDROID_KEYSTORE_PASSWORD`, `ANDROID_KEY_ALIAS`,
`ANDROID_KEY_PASSWORD`. Lose the key and players must uninstall to update
(which deletes `Android/data/com.fthdgn.engstrom/files/`); back it up.

A debug APK's key is the machine's own: over an APK from another machine
(or the release) it installs only after uninstalling that one.

What the build does:

1. **SDL's Java side**: the `sdlJava` task fetches SDL's
   `android-project/app/src/main/java` at that tag (a sparse, shallow clone
   into `app/build/`), so the Java and the C side are always the same
   version. Engstrom's activity (`com.fthdgn.engstrom.EngstromActivity`)
   is SDL's, loading only `libmain.so`: SDL is linked into it statically.
2. **The game**: the repository's CMake project, target `engstrom`, which
   on Android is a shared library named `main` (src/apps/engstrom), for
   `arm64-v8a` (phones) and `x86_64` (the emulator). `main.cpp` includes
   `SDL_main.h` there: SDL's activity calls the game's `main`. The CMake
   build lives in `build/android/` (short paths: the dependencies' source
   trees nest deep). Don't delete only its `CMakeCache.txt`: Ninja then
   re-runs CMake without Gradle's Android settings and configures a build
   for the PC; to configure again, delete all of `build/android/` and
   `android/app/build/intermediates/cxx/`.
   FFmpeg (movies, music): `tools/android/build_ffmpeg.sh` builds it with
   the NDK for both ABIs into `build/deps/ffmpeg-android-<arch>`, where
   CMake finds it (on Windows from MSYS2's shell, which has make). Its
   names are kept inside `libmain.so` (`--exclude-libs`): its arm64
   assembly reaches its tables directly. Files in a chosen folder reach
   FFmpeg through `core::storage` (an AVIO context of its own,
   `decoder_ffmpeg.cpp`).
3. **Engstrom's own files**: `config/` and `data/` go into the APK's
   assets with a list of them, `engstrom-files.txt` (the version, then each
   file's MD5 and path).

## Files

- **Engstrom's own files**: an APK's assets cannot be read as files, so at
  start the game copies them into the app's internal storage
  (`files/program/`) when the APK's list differs from the copy's (a new
  APK), then uses that folder as its program folder
  (`src/platform/sdl3/android_files.cpp`).
- **The game's files** (the user's Juiced folder) and **Engstrom's own**
  (settings, saves, the log): the app's external files folder,
  `Android/data/com.fthdgn.engstrom/files/`, reachable over USB from a PC
  and with `adb push`. Their names never clash.
- **Or a folder the player chooses**, anywhere on the device (Download, a
  memory card): when Engstrom cannot find Juiced, the error screen's tap
  or button opens Android's folder picker (`ACTION_OPEN_DOCUMENT_TREE`;
  Back quits), and Engstrom starts again with the chosen folder. Android
  lets apps read such a folder only through its documents provider, not by
  path: `EngstromActivity.java` keeps the permission, lists the tree once a
  run (about 1.5 s for the 1750 entries of an install, on the emulator)
  and opens files as descriptors; `src/platform/sdl3/android_picked_folder.cpp`
  serves that list as a `core::storage` tree at `/@picked/` (descriptors
  kept for the next read, read with `pread`). The folder's address is kept
  in `picked-folder.txt` in Engstrom's own folder; it is tried first at
  every start, and the error screen says so when it can no longer be read.
  The error screen lists only the places that fit a phone (the folder
  chosen, the app's folder) and leads with choosing.
- **SDL stays up from the error screen to the game.** The error screen's
  window used to quit SDL when it closed, and the game set it up again;
  on the emulator (2026-12-20) that hung after a folder was chosen, in
  `SDL_Quit` waiting for Android's sensor thread (`SDL_QuitSensors`), a
  black screen. On Android and iOS a window no longer quits SDL
  (`Sdl3Window`'s destructor); the program's end does.

## Typing

The name and text screens (a new driver, the crew, the online account)
open Android's own keyboard while the player is using touch (the last
input a tap, and the screen has a keyboard: `SDL_HasScreenKeyboardSupport`);
with a pad or keys used last, the game's own grid as on every target.
SDL's text events go to the field (ASCII only, as the game's font);
backspace deletes, Enter is DONE; a password field asks for a hidden
one. The field's place is given to Android (`SDL_SetTextInputArea`), which
pans the screen up to keep it above the keyboard; the keyboard opens once
the screen has drawn (its place known) and a tap brings it back once the
player has put it away. Checked on the emulator (Gboard, 2026-12-20).
iOS uses the same code (SDL's UIKit keyboard). Only the phones: the
consoles keep the game's grid (`Sdl3Window::hasScreenKeyboard`). On the
Vita (0.2.3) SDL's keyboard dialog opened but never showed, as vitaGL
draws a system dialog only when a frame is presented for it
(`vglSwapBuffers(GL_TRUE)`), and the grid waited on it.

## Staying alive

Android restarts an activity on any configuration change it does not
declare as handled (`android:configChanges`), and SDL's activity starting
again starts the game again from its first screen. The manifest declares
SDL's own list plus `density`: a foldable's two screens differ in it (the
Galaxy Z Flip7's main screen 480 dpi, its cover screen 380), so folding
it restarted the game. Home and back again keeps the process and its
place (checked on the Flip7: a minute away from the menus). Android may
still end a game left in the background long enough; nothing is kept for
that yet.

## LAN

Android's Wi-Fi drops incoming broadcast and multicast packets unless the
app holds a `WifiManager.MulticastLock`. Without it, Engstrom can still
**join** a LAN game (it broadcasts a search and the host answers by
unicast, which is not dropped), but it cannot **host**: the host is found
only by receiving the searchers' broadcast, and that never arrives. So
`EngstromActivity` holds a multicast lock while in the foreground
(`onResume`/`onPause`), with the `CHANGE_WIFI_MULTICAST_STATE` permission.
It also holds a Wi-Fi lock (`WIFI_MODE_FULL_LOW_LATENCY`, or
`FULL_HIGH_PERF` before API 29), which keeps the radio awake: without it a
host still appears, but slowly, because the radio only takes in broadcasts
at its power-save wake-ups. Gameplay is unicast and needs neither.
Found on the console test (2026-12-11): a PC-hosted three-way race worked,
but an Android host was invisible to the others (multicast lock), then slow
to appear once it could be seen (Wi-Fi lock).

## The GPU

SDL_gpu draws with Vulkan. Of the features SDL asks a Vulkan device for by
default, the renderer uses only depth clamping: the others (anisotropy,
clip distances, the first instance of indirect draws) are not asked for,
so GPUs without them, common in phones, still qualify. A GPU without depth
clamping too gets a device without it, and the pipelines clip depth
instead (`device_sdl_gpu.cpp`, `createDevice`; the log says so).

## Open

- Phones: the Galaxy Z Flip7 (Xclipse 950, AMD RDNA) first, then the
  Galaxy S25 Ultra (Adreno 830).
- The first start on the emulator once logged "Failed to bind memory for
  buffer" for every upload (the error screen fell back to its pixel
  font); the later starts did not. Cause unknown. Seen again 2026-12-20:
  the attract demo's race stopped with `SDL_CreateGPUTransferBuffer:
  Failed to bind memory for buffer!` (the emulator only so far).
- Menu music and sounds were silent on a phone after choosing the folder
  (2026-12-20, a release build); the emulator played them. Most likely
  SDL quit and set up again (above, fixed since); to be checked on the
  phone.
- The error screen's other problems say "Press any key or button": a
  phone should say tap.
- Touch controls in races: a layout per race type (docs/port/touch.md,
  "Open").
- The store (Google Play: an app bundle, Play App Signing).
