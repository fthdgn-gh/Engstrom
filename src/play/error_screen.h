#pragma once

// A problem shown on screen before Engstrom quits (docs/port/frontend.md,
// "When Engstrom cannot start"): in a window of its own, in Engstrom's own
// pixel font, so it needs none of the game's files: the problem, where
// Engstrom looked, what to do, and where the log is. Any key or button
// quits.

#include "play/problem.h"

#include <string>

namespace play {

struct ErrorScreenOptions {
    int width = 1280, height = 720;  // the window's size (consoles: their screen)
    std::string shot;                // (testing) a PNG of the screen taken here, then it quits
};

// Shows `problem` until the player quits; logs it first. Returns false when
// no window could be opened (the log has it then).
bool showProblem(const Problem& problem, const ErrorScreenOptions& options = {});

// A problem from an exception's text (anything else that stopped Engstrom;
// a ProblemError carries its own: ProblemError::problem()).
Problem problemFrom(const std::exception& e);

} // namespace play
