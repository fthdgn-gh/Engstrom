// The game's folder chosen with Android's folder picker (docs/port/android.md,
// "Files"): its files are not reachable by path, so they are listed once and
// served through core::storage at kRoot. Only built for Android.
#pragma once

#include <string>

namespace platform::android_picked {

constexpr const char* kRoot = "/@picked";

// The folder chosen before (its address kept in the user folder), served at
// kRoot if Android still lets Engstrom read it. "" when none was chosen;
// `readable` false when one was but can no longer be read.
std::string folder(bool& readable);

// Opens the picker (Android's own screen, over Engstrom's).
void pick();
// How it went: 0 still open (or not opened), 1 a folder chosen (now kept and
// served at kRoot), 2 closed without one.
int pickState();

} // namespace platform::android_picked
