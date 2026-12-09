#pragma once

// The flow between front-end windows, as data (config/frontend.toml, and the
// same file in mods): what each menu action does, each window's screen kind
// and settings, and the message boxes. docs/port/frontend.md, "The flow as
// data". A TOML file (core/config_file.h):
//
//   [window.<name>]    kind = "<Kind>", then its settings
//   [message.<name>]   its settings
//   on.<action> = "<move> [<target>]"   in either: what the action does there
//
// Moves: goto, goto_after_exit, open, close, replace, overlay, message
// (the target names a message), quit. A later file added replaces the
// settings of the window or message with its name (a table with only `on`
// keeps them), and its actions replace those with their names. The app adds
// the port's file, then each mod's.

#include "frontend/navigator.h"

#include <map>
#include <optional>
#include <set>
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
        std::map<std::string, std::string> settings;            // lower-case keys; single values
        std::map<std::string, std::vector<std::string>> lists;  // lower-case keys; arrays
        std::string get(const std::string& key, const std::string& fallback = {}) const;
        float number(const std::string& key, float fallback) const;
        // An array's values; a single value as a list of one; none when not set.
        std::vector<std::string> list(const std::string& key) const;
        // The same, as set for a target (`target.<name>.<key>`, e.g.
        // target.vita.erase), else for its family (the target's name up to a
        // '-': target.linux.lines for linux-arm64), else for all (`key`).
        std::vector<std::string> list(const std::string& key, const std::string& target) const;
    };

    // Adds a flow file. Throws core::ParseError naming `source` and the
    // line of what is malformed.
    // `fromMod`: a mod's, which cannot change what is locked.
    void add(const std::string& text, const std::string& source, bool fromMod = false);

    // What only the port's own flow sets (the MODS screen, the way out of
    // a mod): a window or message (`kind` "window" / "message") with its
    // routes; one route (`action` given); or one setting of a window
    // (`setting` given), kept as the port has it.
    void lock(const std::string& kind, const std::string& name, const std::string& action = {},
              const std::string& setting = {});

    // What `action` (any case) does in `window`; none when not listed.
    std::optional<Route> route(const std::string& window, const std::string& action) const;
    const Entry* window(const std::string& name) const;
    const Entry* message(const std::string& name) const;
    std::vector<std::string> windows() const;  // every window named, lower case

private:
    std::map<std::string, std::map<std::string, Route>> routes_;  // lower-case window, action
    std::map<std::string, Entry> windows_, messages_;             // by lower-case name
    std::set<std::string>
        locked_;  // "window:<name>", "message:<name>", "route:<window>:<action>", "setting:<window>:<key>"
};

} // namespace frontend
