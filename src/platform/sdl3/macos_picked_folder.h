// The game's folder chosen with macOS's folder dialog (docs/port/building.md,
// "Choosing the game's folder on macOS"): SDL's, a sheet over Engstrom's
// window. Engstrom is not sandboxed, so the folder is kept as its path
// (picked-folder.txt in the user's folder) and read by path from then on.
// Only built for macOS.
#pragma once

#include <string>

namespace platform::macos_picked {

// The folder chosen before, its path; "" when none was chosen. `readable`
// is always true (a folder gone is the game search's "no such folder").
std::string folder(bool& readable);

// Forgets the folder chosen (picked-folder.txt removed).
void forget();

// Opens the dialog (a sheet over Engstrom's window).
void pick();
// How it went: 0 still open (or not opened), 1 a folder chosen (kept),
// 2 closed without one.
int pickState();

} // namespace platform::macos_picked
