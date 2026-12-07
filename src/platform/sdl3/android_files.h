// Android's folders (docs/port/android.md, "Files"). Only built for Android.
#pragma once

#include <string>

namespace platform::android_files {

// The app's external files folder (Android/data/<app id>/files/, reachable
// over USB and adb), with a trailing '/': Engstrom's settings, saves and log,
// and the place the game's files are looked for. Empty when Android has none.
std::string userFolder();

// Engstrom's own files (config/, data/), copied out of the APK's assets into
// the app's internal storage when the APK's list of them (engstrom-files.txt,
// made by android/app/build.gradle) differs from the copy's; the folder, with
// a trailing '/', or empty when the copy failed.
std::string programFolder();

} // namespace platform::android_files
