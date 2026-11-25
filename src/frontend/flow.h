#pragma once

// The flow between front-end windows, as data (config/frontend.txt, and the
// same file in mods): what each menu action does, each window's screen kind
// and settings, and the message boxes. docs/port/frontend.md, "The flow as
// data". Lines:
//
//   # a comment
//   window <name> kind <Kind> [<key> <value>]...
//   message <name> [<key> <value>]...
//   <window> <action> <move> [<target>]
//
// A value with spaces is written in double quotes.
//
// Moves: goto, goto_after_exit, open, close, replace, overlay, message
// (the target names a message), quit. Later lines replace earlier ones with
// the same window and action (or the same window or message name), so a
// mod's file read after the game's changes what it names.

#include "frontend/navigator.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace frontend {

class Flow {
public:
    struct Route {
        enum class Kind { Move, Message, Quit };
        Kind kind = Kind::Move;
        Navigator::Move move = Navigator::Move::SwitchTo;
        std::string target;  // the window (Move) or message (Message)
    };
    struct Entry {  // a window or a message: its settings
        std::string name;
        std::map<std::string, std::string> settings;  // lower-case keys
        std::string get(const std::string& key, const std::string& fallback = {}) const;
        float number(const std::string& key, float fallback) const;
    };

    // Adds a file's lines. Throws core::ParseError naming `source` and the
    // line on a malformed one.
    void add(const std::string& text, const std::string& source);

    // What `action` (any case) does in `window`; none when not listed.
    std::optional<Route> route(const std::string& window, const std::string& action) const;
    const Entry* window(const std::string& name) const;
    const Entry* message(const std::string& name) const;
    std::vector<std::string> windows() const;  // every window named, lower case

private:
    std::map<std::string, std::map<std::string, Route>> routes_;  // lower-case window, action
    std::map<std::string, Entry> windows_, messages_;             // by lower-case name
};

} // namespace frontend
