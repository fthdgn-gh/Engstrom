#pragma once

// A problem Engstrom cannot go on from, told to the player on screen
// (play::showProblem) and in the log: what is wrong, where Engstrom looked,
// what to do. Thrown as ProblemError from wherever it is found.

#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace play {

struct Problem {
    std::string title;              // a line, e.g. "Engstrom can't find Juiced"
    std::vector<std::string> what;  // what is wrong, a paragraph a string
    struct Place {
        std::string where;    // how Engstrom came to it ("the folder you gave")
        std::string folder;   // the path, as written ("" none)
        std::string verdict;  // what it found there
    };
    std::vector<Place> looked;      // where Engstrom looked
    std::vector<std::string> todo;  // what to do, a step a string

    // The whole problem as text (the log's copy).
    std::string text() const;
};

class ProblemError : public std::runtime_error {
public:
    // what() is the whole problem as text (callers that only print it).
    explicit ProblemError(Problem problem) : std::runtime_error(problem.text()), problem_(std::move(problem)) {}
    const Problem& problem() const { return problem_; }

private:
    Problem problem_;
};

} // namespace play
