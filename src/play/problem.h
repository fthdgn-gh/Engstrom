#pragma once

// A problem Engstrom cannot go on from, told to the player on screen
// (play::showProblem) and in the log: what is wrong, where Engstrom looked,
// what to do. Its texts are message ids of the error screen's table
// (data/error-screen.toml, every game language), formatted as shown.
// Thrown as ProblemError from wherever it is found.

#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace play {

// A text: a message id with its arguments ({0}, {1} in the message), or
// (no id) `raw` as it is (a path, a file name, an exception's own words).
struct Message {
    std::string id;
    std::vector<Message> args;
    std::string raw;

    static Message text(std::string id, std::vector<Message> args = {}) { return {std::move(id), std::move(args), {}}; }
    static Message plain(std::string raw) { return {{}, {}, std::move(raw)}; }
    // The items joined with ", ".
    static Message list(std::vector<Message> items) { return {"#list", std::move(items), {}}; }
};

struct Problem {
    Message title;
    std::vector<Message> what;  // what is wrong, a paragraph each
    struct Place {
        Message where;       // how Engstrom came to it
        std::string folder;  // the path, as written ("" none)
        Message verdict;     // what it found there
    };
    std::vector<Place> looked;  // where Engstrom looked
    std::vector<Message> todo;  // what to do, a step each
    // The game's folder is the problem: the system's folder picker
    // (platform::canPickGameFolder) can fix it from the error screen.
    bool chooseFolder = false;

    // The whole problem as text in English (the log's copy, what()).
    std::string text() const;
};

class ProblemError : public std::runtime_error {
public:
    explicit ProblemError(Problem problem) : std::runtime_error(problem.text()), problem_(std::move(problem)) {}
    const Problem& problem() const { return problem_; }

private:
    Problem problem_;
};

} // namespace play
