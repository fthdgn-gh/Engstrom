#include "frontend/flow.h"

#include "core/byte_reader.h"
#include "core/text.h"

#include <cctype>
#include <cstdlib>
#include <sstream>

namespace frontend {

namespace {

std::vector<std::string> words(const std::string& line) {
    // Words split at spaces; "a quoted text" is one word.
    std::vector<std::string> out;
    size_t i = 0;
    while (i < line.size()) {
        while (i < line.size() && std::isspace(static_cast<unsigned char>(line[i]))) ++i;
        if (i >= line.size()) break;
        if (line[i] == '"') {
            const size_t end = line.find('"', i + 1);
            out.push_back(line.substr(i + 1, end == std::string::npos ? std::string::npos : end - i - 1));
            i = end == std::string::npos ? line.size() : end + 1;
        } else {
            const size_t start = i;
            while (i < line.size() && !std::isspace(static_cast<unsigned char>(line[i]))) ++i;
            out.push_back(line.substr(start, i - start));
        }
    }
    return out;
}

} // namespace

std::string Flow::Entry::get(const std::string& key, const std::string& fallback) const {
    const auto it = settings.find(core::toLower(key));
    return it == settings.end() ? fallback : it->second;
}

float Flow::Entry::number(const std::string& key, float fallback) const {
    const std::string v = get(key);
    if (v.empty()) return fallback;
    char* end = nullptr;
    const float f = std::strtof(v.c_str(), &end);
    return end != v.c_str() ? f : fallback;
}

void Flow::add(const std::string& text, const std::string& source) {
    std::istringstream in(text);
    std::string line;
    int number = 0;
    while (std::getline(in, line)) {
        ++number;
        // A '#' outside quotes starts a comment.
        bool quoted = false;
        for (size_t i = 0; i < line.size(); ++i) {
            if (line[i] == '"') quoted = !quoted;
            if (line[i] == '#' && !quoted) {
                line.resize(i);
                break;
            }
        }
        const std::vector<std::string> w = words(line);
        if (w.empty()) continue;
        const auto fail = [&](const std::string& why) {
            throw core::ParseError(source + " line " + std::to_string(number) + ": " + why);
        };
        const std::string first = core::toLower(w[0]);
        if (first == "window" || first == "message") {
            if (w.size() < 2 || w.size() % 2 != 0) fail("expected a name and key-value pairs");
            Entry e;
            e.name = w[1];
            for (size_t i = 2; i + 1 < w.size(); i += 2) e.settings[core::toLower(w[i])] = w[i + 1];
            (first == "window" ? windows_ : messages_)[core::toLower(w[1])] = e;
            continue;
        }
        if (w.size() < 3) fail("expected <window> <action> <move> [<target>]");
        const std::string move = core::toLower(w[2]);
        Route r;
        const bool needsTarget = move != "close" && move != "quit";
        if (needsTarget && w.size() < 4) fail("the move '" + w[2] + "' needs a target");
        if (w.size() > 4) fail("too many words");
        if (w.size() == 4) r.target = w[3];
        if (move == "goto") {
            r.move = Navigator::Move::SwitchTo;
        } else if (move == "goto_after_exit") {
            r.move = Navigator::Move::SwitchAfterExit;
        } else if (move == "open") {
            r.move = Navigator::Move::Open;
        } else if (move == "close") {
            r.move = Navigator::Move::Close;
        } else if (move == "replace") {
            r.move = Navigator::Move::Replace;
        } else if (move == "overlay") {
            r.move = Navigator::Move::Overlay;
        } else if (move == "message") {
            r.kind = Route::Kind::Message;
        } else if (move == "quit") {
            r.kind = Route::Kind::Quit;
        } else {
            fail("unknown move '" + w[2] + "'");
        }
        routes_[core::toLower(w[0])][core::toLower(w[1])] = r;
    }
}

std::optional<Flow::Route> Flow::route(const std::string& window, const std::string& action) const {
    const auto wi = routes_.find(core::toLower(window));
    if (wi == routes_.end()) return std::nullopt;
    const auto ai = wi->second.find(core::toLower(action));
    if (ai == wi->second.end()) return std::nullopt;
    return ai->second;
}

const Flow::Entry* Flow::window(const std::string& name) const {
    const auto it = windows_.find(core::toLower(name));
    return it == windows_.end() ? nullptr : &it->second;
}

const Flow::Entry* Flow::message(const std::string& name) const {
    const auto it = messages_.find(core::toLower(name));
    return it == messages_.end() ? nullptr : &it->second;
}

std::vector<std::string> Flow::windows() const {
    std::vector<std::string> out;
    for (const auto& [name, entry] : windows_) out.push_back(name);
    return out;
}

} // namespace frontend
