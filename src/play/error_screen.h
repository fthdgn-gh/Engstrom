#pragma once

// A problem shown on screen before Engstrom quits (docs/port/frontend.md,
// "When Engstrom cannot start"): in a window of its own, in Engstrom's own
// font (compiled in), so it needs none of the game's files nor the port's:
// the problem, where Engstrom looked, what to do, where the log is; in
// every language the game has, one after another. Any key or button quits.

#include "play/problem.h"

#include <exception>
#include <functional>
#include <string>
#include <vector>

namespace play {

struct ErrorScreenOptions {
    int width = 1280, height = 720;  // the window's size (consoles: their screen)
    // The languages to show first, most wanted first: config/languages.toml
    // ids or ISO 639 codes ("french", "fr"); the rest follow in the table's order.
    std::vector<std::string> preferred;
    float seconds = 12.0f;  // each language's turn
    // (Testing) a folder: problem-<language>.png of each language, then it quits.
    std::string shots;
    // A tap or button opens the system's folder picker instead of quitting
    // (Back quits): the problem's chooseFolder, where there is a picker.
    bool chooseFolder = false;
    // Asked about once a second, where set: true when the problem has gone
    // by itself (a PS5 package's game files appear when its graft lands
    // after the search gave up). The screen then ends with Recovered.
    std::function<bool()> recheck;
};

enum class ProblemEnd {
    Quit,          // the player left the screen
    FolderChosen,  // a folder was chosen (chooseFolder): start again with it
    Recovered,     // the problem went by itself (recheck): start again
    NoWindow,      // none could be opened (the log has it)
};

// Shows `problem` until the player quits (or chooses a folder, or the
// problem goes: recheck); logs it first. Never throws.
ProblemEnd showProblem(const Problem& problem, const ErrorScreenOptions& options = {}) noexcept;

// A problem from an exception's own words (anything else that stopped
// Engstrom; a ProblemError carries its own: ProblemError::problem()).
Problem problemFrom(const std::exception& e);

} // namespace play
