#pragma once

// The front end's sounds by name (SELECT, SWOOSH, CLICK, NO, WARNING...),
// each played at most once every 0.05 s (docs/formats/front-end.md,
// "Menus"). The owner plays what this lets through.

#include <functional>
#include <map>
#include <string>

namespace frontend {

class UiSounds {
public:
    explicit UiSounds(std::function<void(const std::string& name)> play) : play_(std::move(play)) {}

    // Plays `name` unless it played less than 0.05 s ago.
    void play(const std::string& name);
    // Time passes (the front end's step).
    void step(float seconds) { now_ += double(seconds); }

private:
    std::function<void(const std::string&)> play_;
    std::map<std::string, double> last_;  // by lower-case name: when it last played
    double now_ = 0;
};

} // namespace frontend
