// The game's folder chosen with iOS's folder picker (docs/port/ios.md,
// "Choosing a folder"): any folder the Files app reaches (the device, a USB
// drive, iCloud Drive). iOS grants the app that folder; the grant is kept as
// a bookmark, so the folder stays readable by path from then on. Only built
// for iOS.
#pragma once

#include <string>

namespace platform::ios_picked {

// The folder chosen before, its path, now readable; "" when none was chosen.
// `readable` false: one was, but iOS no longer lets Engstrom read it (moved,
// deleted, its drive gone).
std::string folder(bool& readable);

// Opens the picker (iOS's own screen, over Engstrom's).
void pick();
// How it went: 0 still open (or not opened), 1 a folder chosen (kept),
// 2 closed without one.
int pickState();

} // namespace platform::ios_picked
