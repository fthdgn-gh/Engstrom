#include "key_script.h"

#include "core/text.h"
#include "input/controls.h"

#include <cstdlib>
#include <map>
#include <sstream>
#include <stdexcept>

namespace engstrom {

namespace {

constexpr double kHold = 0.1, kGap = 0.15;  // s a tap holds its key; s after it

platform::Key keyNamed(const std::string& word) {
    // The controls files' names (KEY_*), with a few short ones.
    static const std::map<std::string, std::string> shortNames = {
        {"enter", "RETURN"}, {"esc", "ESCAPE"}, {"ins", "INSERT"},     {"del", "DELETE"},
        {"pgup", "PGUP"},    {"pgdn", "PGDN"},  {"backspace", "BACK"},
    };
    const auto it = shortNames.find(word);
    const input::Control c = input::parseControl("KEY_" + (it != shortNames.end() ? it->second : core::toUpper(word)));
    return c.kind == input::Control::Kind::Key ? platform::Key(c.index) : platform::Key::Count;
}

} // namespace

KeyScript::KeyScript(const std::string& script) {
    std::istringstream in(script);
    for (std::string word; std::getline(in, word, ',');) {
        word = core::toLower(core::trim(word));
        if (word.empty()) continue;
        Step s;
        char* end = nullptr;
        const double seconds = std::strtod(word.c_str(), &end);
        if (end && *end == '\0') {
            s.kind = Step::Kind::Wait;
            s.seconds = seconds;
        } else if (word == "shot") {
            s.kind = Step::Kind::Shot;
        } else if (word == "quit") {
            s.kind = Step::Kind::Quit;
        } else {
            s.kind = Step::Kind::Key;
            s.key = keyNamed(word);
            if (s.key == platform::Key::Count) throw std::invalid_argument("--keys: no key '" + word + "'");
        }
        steps_.push_back(s);
    }
}

KeyScript::Due KeyScript::update(double now, platform::Window& window) {
    Due due;
    if (held_ != platform::Key::Count && now >= releaseAt_) {
        window.scriptKey(held_, false);
        held_ = platform::Key::Count;
    }
    while (next_ < steps_.size() && held_ == platform::Key::Count && now >= readyAt_) {
        const Step& s = steps_[next_++];
        switch (s.kind) {
            case Step::Kind::Wait:
                readyAt_ = now + s.seconds;
                break;
            case Step::Kind::Key:
                window.scriptKey(s.key, true);
                held_ = s.key;
                releaseAt_ = now + kHold;
                readyAt_ = releaseAt_ + kGap;
                break;
            case Step::Kind::Shot:
                due.shot = true;
                break;
            case Step::Kind::Quit:
                due.quit = true;
                break;
        }
    }
    return due;
}

} // namespace engstrom
