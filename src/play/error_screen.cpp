#include "play/error_screen.h"

#include "core/log.h"
#include "core/png.h"
#include "gfx/device.h"
#include "platform/platform.h"
#include "play/pixel_font.h"

#include <algorithm>
#include <exception>
#include <memory>
#include <string>
#include <vector>

namespace play {

std::string Problem::text() const {
    std::string out = title;
    for (const std::string& s : what) out += "\n" + s;
    if (!looked.empty()) out += "\nWhere Engstrom looked:";
    for (const Place& p : looked)
        out += "\n  " + p.where + ": " + (p.folder.empty() ? std::string("(none)") : p.folder) + ": " + p.verdict;
    if (!todo.empty()) out += "\nWhat to do:";
    for (const std::string& s : todo) out += "\n  " + s;
    return out;
}

Problem problemFrom(const std::exception& e) {
    if (const auto* p = dynamic_cast<const ProblemError*>(&e)) return p->problem();
    Problem p;
    p.title = "Engstrom stopped";
    p.what = {"Something went wrong and Engstrom cannot go on:", e.what()};
    p.todo = {
        "Check that your Juiced install is complete and that Engstrom's own config and data folders are "
        "next to it.",
        "If it keeps happening, report it with the log below attached."};
    return p;
}

namespace {

// A line of the screen: its text, its size, its colour, its indent.
struct Line {
    std::string text;
    float size = 14;
    const float* colour = nullptr;
    float indent = 0;
};

constexpr float kTitle[4] = {1.0f, 0.72f, 0.2f, 1};
constexpr float kHeading[4] = {0.95f, 0.95f, 0.95f, 1};
constexpr float kBody[4] = {0.78f, 0.78f, 0.8f, 1};
constexpr float kPath[4] = {0.45f, 0.8f, 1.0f, 1};
constexpr float kBad[4] = {1.0f, 0.45f, 0.4f, 1};
constexpr float kDim[4] = {0.55f, 0.55f, 0.6f, 1};

// `text` cut into lines of at most `first` characters (the first) and
// `others` (the rest), at spaces where it can, else (a long path)
// mid-word; nothing changes case.
std::vector<std::string> wrap(const std::string& text, size_t first, size_t others) {
    std::vector<std::string> out;
    std::string rest = text;
    for (;;) {
        const size_t columns = std::max<size_t>(out.empty() ? first : others, 8);
        if (rest.size() <= columns) break;
        size_t cut = rest.rfind(' ', columns);
        if (cut == std::string::npos || cut < columns / 2) cut = columns;
        out.push_back(rest.substr(0, cut));
        rest = rest.substr(cut);
        if (!rest.empty() && rest.front() == ' ') rest.erase(0, 1);
    }
    out.push_back(rest);
    return out;
}

// The problem laid out for a frame `width` units wide (720 high).
std::vector<Line> layout(const Problem& p, float width, float size) {
    const float margin = 48;
    const auto columns = [&](float s, float indent) { return size_t((width - 2 * margin - indent) / (s * 6 / 7)); };
    std::vector<Line> lines;
    // A bullet's further lines sit under its text, not its dash.
    const auto add = [&](const std::string& text, float s, const float* colour, float indent = 0) {
        const float hang = text.rfind("- ", 0) == 0 ? 2 * s * 6 / 7 : 0;
        const std::vector<std::string> parts = wrap(text, columns(s, indent), columns(s, indent + hang));
        for (size_t i = 0; i < parts.size(); ++i)
            lines.push_back({parts[i], s, colour, i == 0 ? indent : indent + hang});
    };
    add(p.title, size * 2, kTitle);
    lines.push_back({"", size, kBody});
    for (const std::string& s : p.what) add(s, size, kBody);
    if (!p.looked.empty()) {
        lines.push_back({"", size, kBody});
        add("Where Engstrom looked:", size, kHeading);
        for (const Problem::Place& place : p.looked) {
            add("- " + place.where + ":", size, kBody, size);
            add(place.folder.empty() ? std::string("(none)") : place.folder, size, kPath, size * 3);
            add(place.verdict, size, kBad, size * 3);
        }
    }
    if (!p.todo.empty()) {
        lines.push_back({"", size, kBody});
        add("What to do:", size, kHeading);
        for (const std::string& s : p.todo) add("- " + s, size, kBody, size);
    }
    lines.push_back({"", size, kBody});
    const std::string settings = platform::settingsFolder();
    if (!settings.empty()) add("The log: " + settings + "engstrom.log", size, kDim);
    lines.push_back({"", size, kBody});
    add("Press any key or button to quit.", size, kHeading);
    return lines;
}

float height(const std::vector<Line>& lines) {
    float h = 0;
    for (const Line& l : lines) h += l.size * 1.6f;
    return h;
}

bool anyHeld(const platform::Devices& d) {
    if (std::any_of(d.keys.begin(), d.keys.end(), [](bool k) { return k; })) return true;
    for (const platform::Gamepad& pad : d.gamepads) {
        if (std::any_of(pad.buttons.begin(), pad.buttons.end(), [](bool b) { return b; })) return true;
    }
    for (const platform::Joystick& stick : d.joysticks) {
        if (std::any_of(stick.buttons.begin(), stick.buttons.end(), [](bool b) { return b; })) return true;
    }
    return false;
}

} // namespace

bool showProblem(const Problem& problem, const ErrorScreenOptions& options) {
    core::logError(problem.text());
    std::unique_ptr<platform::Window> window;
    std::unique_ptr<gfx::Device> device;
    try {
        window = platform::createWindow("Engstrom", options.width, options.height);
        device = gfx::createDevice(*window);
    } catch (const std::exception& e) {
        core::logError(std::string("no window for the problem: ") + e.what());
        return false;
    }
    PixelFont font(*device);
    // Keys held as it opens (the press that started Engstrom) count only
    // once let go.
    bool released = false;
    int frames = 0;
    for (;;) {
        platform::InputState input;
        window->pollEvents(input);
        if (input.quitRequested) break;
        const bool held = anyHeld(window->devices());
        if (!held) released = true;
        if (released && held) break;

        gfx::FrameParams frame;
        frame.clearColour[0] = 0.06f, frame.clearColour[1] = 0.06f, frame.clearColour[2] = 0.08f;
        if (!device->beginFrame(frame)) continue;
        const float width = 720.0f * device->frameAspect();
        // The text's size: 14 units a capital, smaller when it would not fit.
        float size = 14;
        std::vector<Line> lines = layout(problem, width, size);
        while (size > 7 && height(lines) > 720 - 2 * 36) {
            size -= 1;
            lines = layout(problem, width, size);
        }
        float y = std::max(36.0f, (720 - height(lines)) / 2);
        for (const Line& l : lines) {
            font.draw(*device, l.text, 48 + l.indent, y, l.size, l.colour, PixelFont::Case::AsWritten);
            y += l.size * 1.6f;
        }
        device->endFrame();
        if (!options.shot.empty() && ++frames == 3) {
            gfx::Image image = device->captureFrame();
            for (size_t p = 3; p < image.rgba.size(); p += 4) image.rgba[p] = 255;
            core::writePng(options.shot, image.width, image.height, image.rgba);
            break;
        }
    }
    return true;
}

} // namespace play
