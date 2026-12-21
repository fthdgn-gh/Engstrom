#include "key_script.h"

#include "core/log.h"
#include "core/text.h"
#include "input/controls.h"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <sstream>
#include <stdexcept>

namespace engstrom {

namespace {

constexpr double kHold = 0.1, kGap = 0.15;            // s a tap holds its key; s after it
constexpr double kSettle = 0.5, kUntilLimit = 120.0;  // until: the screen's settling; the wait's limit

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

// A virtual pad's control by name: a button (padButton) or a trigger (padAxis).
bool padNamed(const std::string& word, int& button, int& axis) {
    using B = platform::GamepadButton;
    using A = platform::GamepadAxis;
    static const std::map<std::string, B> buttons = {
        {"pad_a", B::South},     {"pad_b", B::East},        {"pad_x", B::West},          {"pad_y", B::North},
        {"pad_up", B::DpadUp},   {"pad_down", B::DpadDown}, {"pad_left", B::DpadLeft},   {"pad_right", B::DpadRight},
        {"pad_start", B::Start}, {"pad_back", B::Back},     {"pad_lb", B::LeftShoulder}, {"pad_rb", B::RightShoulder},
    };
    if (auto it = buttons.find(word); it != buttons.end()) {
        button = int(it->second);
        return true;
    }
    if (word == "pad_lt" || word == "pad_rt") {
        axis = int(word == "pad_lt" ? A::LeftTrigger : A::RightTrigger);
        return true;
    }
    return false;
}

} // namespace

KeyScript::KeyScript(const std::string& script) {
    std::istringstream in(script);
    for (std::string word; std::getline(in, word, ',');) {
        word = core::toLower(core::trim(word));
        if (word.empty()) continue;
        Step s;
        s.seconds = kHold;
        if (word.rfind("text:", 0) == 0) {
            s.kind = Step::Kind::Text;
            s.screen = word.substr(5);
            steps_.push_back(s);
            continue;
        }
        if (word.rfind("until:", 0) == 0) {
            s.kind = Step::Kind::Until;
            s.screen = word.substr(6);
            steps_.push_back(s);
            continue;
        }
        // "if:<screen>:step": the step only while that screen is up.
        if (word.rfind("if:", 0) == 0) {
            const size_t colon = word.find(':', 3);
            if (colon == std::string::npos) throw std::invalid_argument("--keys: bad '" + word + "'");
            s.onlyOn = word.substr(3, colon - 3);
            word = word.substr(colon + 1);
        }
        // "tap:<x>:<y>[:<seconds>]": a finger's tap there (held that long).
        if (word.rfind("tap:", 0) == 0) {
            char* end = nullptr;
            s.kind = Step::Kind::Tap;
            s.x = std::strtof(word.c_str() + 4, &end);
            if (!end || *end != ':') throw std::invalid_argument("--keys: bad tap '" + word + "'");
            s.y = std::strtof(end + 1, &end);
            s.seconds = 0.08;
            if (end && *end == ':') s.seconds = std::strtod(end + 1, &end);  // ":<seconds>": held that long
            if (!end || *end != '\0' || s.seconds <= 0) throw std::invalid_argument("--keys: bad tap '" + word + "'");
            steps_.push_back(s);
            continue;
        }
        // "drag:<x>:<y>:<x2>:<y2>[:<seconds>]": a finger moved from one to the other.
        if (word.rfind("drag:", 0) == 0) {
            const std::string bad = "--keys: bad drag '" + word + "'";
            char* end = nullptr;
            s.kind = Step::Kind::Tap;
            s.drag = true;
            float* at[4] = {&s.x, &s.y, &s.x2, &s.y2};
            const char* from = word.c_str() + 5;
            for (int i = 0; i < 4; ++i) {
                *at[i] = std::strtof(from, &end);
                if (!end || end == from || (i < 3 && *end != ':')) throw std::invalid_argument(bad);
                from = end + 1;
            }
            s.seconds = 0.3;
            if (*end == ':') s.seconds = std::strtod(end + 1, &end);
            if (!end || *end != '\0' || s.seconds <= 0) throw std::invalid_argument(bad);
            steps_.push_back(s);
            continue;
        }
        // "hover:<x>:<y>": the mouse moved there; "wheel:<notches>": its wheel turned.
        if (word.rfind("hover:", 0) == 0) {
            char* end = nullptr;
            s.kind = Step::Kind::Hover;
            s.x = std::strtof(word.c_str() + 6, &end);
            if (!end || *end != ':') throw std::invalid_argument("--keys: bad hover '" + word + "'");
            s.y = std::strtof(end + 1, &end);
            if (!end || *end != '\0') throw std::invalid_argument("--keys: bad hover '" + word + "'");
            steps_.push_back(s);
            continue;
        }
        if (word.rfind("wheel:", 0) == 0) {
            char* end = nullptr;
            s.kind = Step::Kind::Wheel;
            s.x = std::strtof(word.c_str() + 6, &end);
            if (!end || *end != '\0' || s.x == 0.0f) throw std::invalid_argument("--keys: bad wheel '" + word + "'");
            steps_.push_back(s);
            continue;
        }
        // "word:seconds": a key or pad button held that long ("arcade:<n>"
        // is a command).
        if (const size_t colon = word.find(':');
            colon != std::string::npos && word.rfind("arcade:", 0) != 0 && word.rfind("challenge:", 0) != 0) {
            char* held = nullptr;
            const double hold = std::strtod(word.c_str() + colon + 1, &held);
            if (!held || *held != '\0' || hold <= 0) throw std::invalid_argument("--keys: bad hold '" + word + "'");
            s.seconds = hold;
            word.resize(colon);
        }
        char* end = nullptr;
        const double seconds = std::strtod(word.c_str(), &end);
        if (end && *end == '\0') {
            s.kind = Step::Kind::Wait;
            s.seconds = seconds;
        } else if (word == "shot") {
            s.kind = Step::Kind::Shot;
        } else if (word == "quit") {
            s.kind = Step::Kind::Quit;
        } else if (word == "event" || word == "pinkslip" || word == "teamrace" || word == "start" ||
                   word.rfind("arcade:", 0) == 0 || word.rfind("challenge:", 0) == 0) {
            s.kind = Step::Kind::Command;
            s.screen = word;
        } else if (word == "pad_unplug" || word == "pad_plug") {
            s.kind = Step::Kind::PadConnected;
            s.connected = word == "pad_plug";
        } else if (padNamed(word, s.padButton, s.padAxis)) {
            s.kind = Step::Kind::Pad;
        } else {
            s.kind = Step::Kind::Key;
            s.key = keyNamed(word);
            if (s.key == platform::Key::Count) throw std::invalid_argument("--keys: no key '" + word + "'");
        }
        steps_.push_back(s);
    }
}

KeyScript::Due KeyScript::update(double now, platform::Window& window, const std::string& screen, bool message) {
    Due due;
    if (held_ != platform::Key::Count && now >= releaseAt_) {
        window.scriptKey(held_, false);
        held_ = platform::Key::Count;
    }
    if ((heldButton_ >= 0 || heldAxis_ >= 0) && now >= releaseAt_) {
        if (heldButton_ >= 0) window.scriptPadButton(platform::GamepadButton(heldButton_), false);
        if (heldAxis_ >= 0) window.scriptPadAxis(platform::GamepadAxis(heldAxis_), 0.0f);
        heldButton_ = heldAxis_ = -1;
    }
    if (fingerDown_ && fingerDrag_) {
        const double span = releaseAt_ - dragFrom_;
        const float k = span > 0 ? float(std::min(1.0, (now - dragFrom_) / span)) : 1.0f;
        fingerX_ = dragX0_ + (dragX1_ - dragX0_) * k, fingerY_ = dragY0_ + (dragY1_ - dragY0_) * k;
        window.scriptPointer(platform::PointerEvent::Kind::Move, fingerX_, fingerY_);
    }
    if (fingerDown_ && now >= releaseAt_) {
        window.scriptPointer(platform::PointerEvent::Kind::Up, fingerX_, fingerY_);
        fingerDown_ = fingerDrag_ = false;
    }
    while (next_ < steps_.size() && held_ == platform::Key::Count && heldButton_ < 0 && heldAxis_ < 0 && !fingerDown_ &&
           now >= readyAt_) {
        const Step& s = steps_[next_];
        if (s.kind == Step::Kind::Until) {
            // The screen up: on after 0.5 s; else wait (120 s at most).
            if (untilSince_ < 0) untilSince_ = now;
            const bool up = core::toLower(screen) == s.screen;
            if (!up && now - untilSince_ < kUntilLimit) break;
            if (!up) {
                // The script has lost its way: the game closes.
                core::logWarning("--keys: no " + s.screen + " after " + std::to_string(int(kUntilLimit)) +
                                 " s: quitting");
                due.quit = true;
                next_ = steps_.size();
                break;
            }
            untilSince_ = -1;
            ++next_;
            readyAt_ = now + kSettle;
            continue;
        }
        ++next_;
        if (!s.onlyOn.empty() && (s.onlyOn == "message" ? !message : core::toLower(screen) != s.onlyOn)) continue;
        switch (s.kind) {
            case Step::Kind::Wait:
                readyAt_ = now + s.seconds;
                break;
            case Step::Kind::Key:
                window.scriptKey(s.key, true);
                held_ = s.key;
                releaseAt_ = now + s.seconds;
                readyAt_ = releaseAt_ + kGap;
                break;
            case Step::Kind::Pad:
                if (s.padButton >= 0) window.scriptPadButton(platform::GamepadButton(s.padButton), true);
                if (s.padAxis >= 0) window.scriptPadAxis(platform::GamepadAxis(s.padAxis), 1.0f);
                heldButton_ = s.padButton;
                heldAxis_ = s.padAxis;
                releaseAt_ = now + s.seconds;
                readyAt_ = releaseAt_ + kGap;
                break;
            case Step::Kind::PadConnected:
                window.scriptPadConnected(s.connected);
                break;
            case Step::Kind::Tap:
                window.scriptPointer(platform::PointerEvent::Kind::Down, s.x, s.y);
                fingerDown_ = true, fingerX_ = s.x, fingerY_ = s.y;
                fingerDrag_ = s.drag, dragX0_ = s.x, dragY0_ = s.y, dragX1_ = s.x2, dragY1_ = s.y2, dragFrom_ = now;
                releaseAt_ = now + s.seconds;
                readyAt_ = releaseAt_ + kGap;
                break;
            case Step::Kind::Hover:
                window.scriptHover(s.x, s.y);
                readyAt_ = now + kGap;
                break;
            case Step::Kind::Wheel:
                window.scriptWheel(s.x);
                readyAt_ = now + kGap;
                break;
            case Step::Kind::Until:
                break;
            case Step::Kind::Shot:
                due.shot = true;
                break;
            case Step::Kind::Quit:
                due.quit = true;
                break;
            case Step::Kind::Command:
                due.command = s.screen;
                break;
            case Step::Kind::Text:
                due.typed = s.screen;
                readyAt_ = now + kGap;  // the next step in a later frame
                break;
        }
    }
    return due;
}

} // namespace engstrom
