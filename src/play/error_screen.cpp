#include "play/error_screen.h"

#include "core/log.h"
#include "core/png.h"
#include "gfx/device.h"
#include "platform/platform.h"
#include "play/error_texts.h"
#include "play/pixel_font.h"
#include "play/text_font.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

namespace play {

Problem problemFrom(const std::exception& e) {
    Problem p;
    p.title = Message::text("title_stopped");
    p.what = {Message::text("what_stopped"), Message::plain(e.what())};
    p.todo = {Message::text("todo_stopped_check"), Message::text("todo_stopped_report")};
    return p;
}

namespace {

constexpr float kTitle[4] = {1.0f, 0.72f, 0.2f, 1};
constexpr float kHeading[4] = {0.95f, 0.95f, 0.95f, 1};
constexpr float kBody[4] = {0.8f, 0.8f, 0.82f, 1};
constexpr float kPath[4] = {0.45f, 0.8f, 1.0f, 1};
constexpr float kBad[4] = {1.0f, 0.45f, 0.4f, 1};
constexpr float kDim[4] = {0.55f, 0.55f, 0.6f, 1};
constexpr float kTitleScale = 1.6f;           // the title's size over the text's
const std::string kBullet = "\xe2\x80\xa2 ";  // U+2022 and a space

// What draws the text: Engstrom's font, or (when that cannot be set up) the
// pixel font. Sizes and positions in the frame's pixels.
class Pen {
public:
    virtual ~Pen() = default;
    virtual float width(const std::string& text, bool title) const = 0;
    virtual float line(bool title) const = 0;
    virtual void draw(gfx::Device& device, const std::string& text, float x, float y, const float colour[4], bool title,
                      float frameWidth, float frameHeight) const = 0;
};

class FontPen : public Pen {
public:
    FontPen(gfx::Device& device, float size) : body_(device, size), title_(device, size * kTitleScale) {}
    float width(const std::string& text, bool title) const override { return (title ? title_ : body_).width(text); }
    float line(bool title) const override { return (title ? title_ : body_).lineHeight(); }
    void draw(gfx::Device& device, const std::string& text, float x, float y, const float colour[4], bool title,
              float frameWidth, float frameHeight) const override {
        (title ? title_ : body_).draw(device, text, x, y, colour, frameWidth, frameHeight);
    }

private:
    TextFont body_, title_;
};

// The pixel font (its 720-unit frame), a capital `size` pixels high.
class PixelPen : public Pen {
public:
    PixelPen(gfx::Device& device, float size, float frameHeight)
        : font_(device), size_(size), units_(720.0f / frameHeight) {}
    float width(const std::string& text, bool title) const override {
        return PixelFont::width(text, cap(title) * units_) / units_;
    }
    float line(bool title) const override { return cap(title) * 1.8f; }
    void draw(gfx::Device& device, const std::string& text, float x, float y, const float colour[4], bool title, float,
              float) const override {
        font_.draw(device, text, x * units_, y * units_, cap(title) * units_, colour, PixelFont::Case::AsWritten);
    }

private:
    float cap(bool title) const { return size_ * 0.7f * (title ? kTitleScale : 1.0f); }
    PixelFont font_;
    float size_, units_;
};

// A line of the screen: its text, its size, its colour, its indent (pixels).
struct Line {
    std::string text;
    bool title = false;
    const float* colour = kBody;
    float indent = 0;
    bool gap = false;  // a blank line between parts
};

// `text` cut into lines no wider than `first` (the first) and `others`,
// at spaces where it can, else (a long path) between letters.
std::vector<std::string> wrap(const Pen& pen, const std::string& text, bool title, float first, float others) {
    std::vector<std::string> out;
    std::string line, word;
    const auto fits = [&](const std::string& s) { return pen.width(s, title) <= (out.empty() ? first : others); };
    const auto flushWord = [&] {
        if (word.empty()) return;
        const std::string joined = line.empty() ? word : line + " " + word;
        if (fits(joined)) {
            line = joined;
        } else {
            if (!line.empty()) {
                out.push_back(line);
                line.clear();
            }
            // A word longer than a line: cut it between whole characters.
            std::string piece;
            for (size_t i = 0; i < word.size();) {
                size_t n = 1;
                while (i + n < word.size() && (static_cast<unsigned char>(word[i + n]) & 0xc0) == 0x80) ++n;
                const std::string next = piece + word.substr(i, n);
                if (!piece.empty() && !fits(next)) {
                    // A path breaks after its last separator where it can.
                    const size_t cut = piece.find_last_of("\\/");
                    if (cut != std::string::npos && cut + 1 < piece.size() && cut > piece.size() / 2) {
                        out.push_back(piece.substr(0, cut + 1));
                        piece = piece.substr(cut + 1);
                    } else {
                        out.push_back(piece);
                        piece.clear();
                    }
                }
                piece += word.substr(i, n);
                i += n;
            }
            line = piece;
        }
        word.clear();
    };
    for (char c : text) {
        if (c == ' ') {
            flushWord();
        } else {
            word += c;
        }
    }
    flushWord();
    out.push_back(line);
    return out;
}

// The problem in `language`, laid out for a frame `width` wide.
std::vector<Line> layout(const Problem& p, const ErrorLanguage& language, const Pen& pen, float width, float margin,
                         bool chooseFolder) {
    std::vector<Line> lines;
    const float body = pen.line(false);
    const auto text = [&](const Message& m) { return formatMessage(m, language); };
    const auto add = [&](const std::string& s, const float* colour, float indent = 0, bool title = false) {
        // A bullet's further lines sit under its text, not its dash.
        const float hang = s.rfind(kBullet, 0) == 0 ? pen.width(kBullet, title) : 0;
        const float room = width - 2 * margin - indent;
        const std::vector<std::string> parts = wrap(pen, s, title, room, room - hang);
        for (size_t i = 0; i < parts.size(); ++i) lines.push_back({parts[i], title, colour, indent + (i ? hang : 0)});
    };
    const auto gap = [&] { lines.push_back({"", false, kBody, 0, true}); };
    add(text(p.title), kTitle, 0, true);
    gap();
    for (const Message& m : p.what) add(text(m), kBody);
    if (!p.looked.empty()) {
        gap();
        add(text(Message::text("heading_looked")), kHeading);
        for (const Problem::Place& place : p.looked) {
            add(kBullet + text(place.where) + ":", kBody, body);
            add(place.folder.empty() ? text(Message::text("none")) : place.folder, kPath, body * 2);
            add(text(place.verdict), kBad, body * 2);
        }
    }
    if (!p.todo.empty()) {
        gap();
        add(text(Message::text("heading_todo")), kHeading);
        for (const Message& m : p.todo) add(kBullet + text(m), kBody, body);
    }
    gap();
    const std::string settings = platform::settingsFolder();
    if (!settings.empty()) add(text(Message::text("footer_log", {Message::plain(settings + "engstrom.log")})), kDim);
    gap();
    // Choosing: by a tap and Back on a phone, by a click and Esc on a
    // desktop (one with no system place for the game's files). Quitting: a
    // phone (the system's picker and a place for the files) has no keys.
    const bool ownPlace = !platform::gameFolderHints().empty();
    const char* footer = chooseFolder ? (ownPlace ? "footer_choose" : "footer_choose_desktop")
                         : ownPlace && platform::canPickGameFolder() ? "footer_quit_phone"
                                                                     : "footer_quit";
    add(text(Message::text(footer)), kHeading);
    return lines;
}

float heightOf(const std::vector<Line>& lines, const Pen& pen) {
    float h = 0;
    for (const Line& l : lines) h += l.gap ? pen.line(false) * 0.6f : pen.line(l.title);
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

// A pointer went down this frame: a click (macOS) or a tap.
bool clicked(const platform::Devices& d) {
    return std::any_of(d.pointerEvents.begin(), d.pointerEvents.end(),
                       [](const platform::PointerEvent& e) { return e.kind == platform::PointerEvent::Kind::Down; });
}

// The languages in the order shown: the wanted ones first.
std::vector<const ErrorLanguage*> languageOrder(const std::vector<std::string>& preferred) {
    std::vector<const ErrorLanguage*> order;
    const auto add = [&](const ErrorLanguage& l) {
        if (std::find(order.begin(), order.end(), &l) == order.end()) order.push_back(&l);
    };
    for (const std::string& want : preferred) {
        for (const ErrorLanguage& l : errorLanguages()) {
            if (!want.empty() && (want == l.id || want == l.locale)) add(l);
        }
    }
    for (const ErrorLanguage& l : errorLanguages()) add(l);
    return order;
}

ProblemEnd run(const Problem& problem, const ErrorScreenOptions& options) {
    std::unique_ptr<platform::Window> window;
    std::unique_ptr<gfx::Device> device;
    try {
        window = platform::createWindow("Engstrom", options.width, options.height);
        device = gfx::createDevice(*window);
    } catch (const std::exception& e) {
        core::logError(std::string("no window for the problem: ") + e.what());
        return ProblemEnd::NoWindow;
    }
    int frameW = options.width, frameH = options.height;
    window->pixelSize(frameW, frameH);
    if (frameW <= 0 || frameH <= 0) frameW = options.width, frameH = options.height;
    const float W = float(frameW), H = float(frameH);
    const float margin = std::round(H * 0.06f);
    std::vector<const ErrorLanguage*> order = languageOrder(options.preferred);

    // One text size for every language: the largest that lets the longest fit.
    std::unique_ptr<Pen> pen;
    std::vector<std::vector<Line>> pages;
    const auto build = [&](float size) {
        try {
            pen = std::make_unique<FontPen>(*device, size);
        } catch (const std::exception& e) {
            core::logWarning(std::string("error screen: ") + e.what() + "; the pixel font, in English");
            pen = std::make_unique<PixelPen>(*device, size, H);
            order.assign(1, &errorLanguages().front());
        }
        pages.clear();
        float tallest = 0;
        for (const ErrorLanguage* l : order) {
            pages.push_back(layout(problem, *l, *pen, W, margin, options.chooseFolder));
            tallest = std::max(tallest, heightOf(pages.back(), *pen));
        }
        return tallest;
    };
    float size = std::max(10.0f, std::round(H / 30.0f));
    while (build(size) > H - 2 * margin && size > 10.0f) size = std::max(10.0f, std::round(size * 0.9f));

    // Each language for its turn, fading in and out; keys held as it opens
    // count only once let go.
    const auto start = std::chrono::steady_clock::now();
    bool released = false;
    size_t shot = 0;
    int frames = 0;
    bool picking = false;  // the system's folder picker is open
    float nextRecheck = 1.0f;
    for (;;) {
        platform::InputState input;
        window->pollEvents(input);
        if (input.quitRequested) break;
        const bool held = anyHeld(window->devices());
        if (!held) released = true;
        if (options.chooseFolder) {
            // A tap or a button opens the picker; Back quits.
            if (picking) {
                const platform::FolderPick pick = platform::folderPickState();
                if (pick == platform::FolderPick::Chosen) return ProblemEnd::FolderChosen;
                if (pick == platform::FolderPick::Cancelled) picking = false, released = false;
            } else if (input.keyEscape) {
                break;
            } else if (input.touched || clicked(window->devices()) || (released && held)) {
                platform::pickGameFolder();
                picking = true;
            }
        } else if (input.touched || (released && held)) {
            break;
        }
        // The picker over the screen: nothing drawn, only its events taken.
        // (iOS takes the game's view away under it, and asking for a frame
        // then waits up to a second each time, which kept the picker from
        // drawing at all: a black screen. The wait lets the system run the
        // picker: on iOS a sleep starved it, black again on a device.)
        if (picking) {
            platform::waitForFolderPick(0.016f);
            continue;
        }

        const float t = std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
        // The problem gone by itself (options.recheck, about once a second,
        // never each frame: it may read files): start again.
        if (options.recheck && t >= nextRecheck) {
            nextRecheck = t + 1.0f;
            bool gone = false;
            try {
                gone = options.recheck();
            } catch (...) {
            }
            if (gone) return ProblemEnd::Recovered;
        }
        size_t page = size_t(t / options.seconds) % pages.size();
        float alpha = 1.0f;
        if (pages.size() > 1) {
            const float into = std::fmod(t, options.seconds);
            alpha = std::clamp(std::min(into, options.seconds - into) / 0.35f, 0.0f, 1.0f);
        }
        if (!options.shots.empty()) page = shot, alpha = 1.0f;

        gfx::FrameParams frame;
        frame.clearColour[0] = 0.06f, frame.clearColour[1] = 0.06f, frame.clearColour[2] = 0.08f;
        if (!device->beginFrame(frame)) continue;
        const std::vector<Line>& lines = pages[page];
        float y = std::round(std::max(margin, (H - heightOf(lines, *pen)) / 2));
        for (const Line& l : lines) {
            if (!l.gap) {
                const float c[4] = {l.colour[0], l.colour[1], l.colour[2], l.colour[3] * alpha};
                pen->draw(*device, l.text, margin + l.indent, y, c, l.title, W, H);
            }
            y += l.gap ? pen->line(false) * 0.6f : pen->line(l.title);
        }
        // Which language, of how many (the next comes by itself).
        if (pages.size() > 1) {
            const std::string which = errorLanguages().empty()                   ? std::string()
                                      : order[page]->text.count("language_name") ? order[page]->text.at("language_name")
                                                                                 : order[page]->id;
            const std::string tag = which + "   " + std::to_string(page + 1) + " / " + std::to_string(pages.size());
            pen->draw(*device, tag, W - margin - pen->width(tag, false), H - margin * 0.5f - pen->line(false), kDim,
                      false, W, H);
        }
        device->endFrame();
        if (!options.shots.empty() && ++frames % 3 == 0) {
            gfx::Image image = device->captureFrame();
            for (size_t p = 3; p < image.rgba.size(); p += 4) image.rgba[p] = 255;
            core::writePng(options.shots + "/problem-" + order[page]->id + ".png", image.width, image.height,
                           image.rgba);
            if (++shot >= pages.size()) break;
        }
    }
    return ProblemEnd::Quit;
}

} // namespace

ProblemEnd showProblem(const Problem& problem, const ErrorScreenOptions& options) noexcept {
    try {
        core::logError(problem.text());
        return run(problem, options);
    } catch (const std::exception& e) {
        core::logError(std::string("the error screen failed: ") + e.what());
    } catch (...) {
        core::logError("the error screen failed");
    }
    return ProblemEnd::NoWindow;
}

} // namespace play
