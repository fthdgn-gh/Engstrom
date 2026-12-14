#include "play/options_screens.h"

#include "core/config_file.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace play {

namespace {

// english.txt lines (docs/formats/front-end.md, "Options").
constexpr size_t kControls = 21, kYes = 105, kNo = 106, kNormal = 179, kHard = 1975, kMph = 1494, kKph = 1495;
constexpr size_t kReflectionNames = 1486, kResetToDefaults = 1609, kSteeringWheel = 1677, kVoice = 1914, kNone = 164;
constexpr float kSlideRate = 0.5f;        // a slider's range a second while a direction is held
constexpr float kSfxPreviewStep = 0.07f;  // the SFX slider clicks every this much of travel

} // namespace

OptionsScreens::OptionsScreens(game::Options& options, const std::vector<std::string>& strings,
                               std::function<void()> changed)
    : options_(options), strings_(strings), changed_(std::move(changed)) {}

std::string OptionsScreens::line(size_t n) const {
    return n < strings_.size() ? strings_[n] : std::string();
}

std::string OptionsScreens::yesNo(bool yes) const {
    return line(yes ? kYes : kNo);
}

void OptionsScreens::showFocus(FrontEndWindow& w) {
    if (!focus_) return;
    for (const std::string& id : focus_->buttons()) w.screen().setHighlighted(id, focus_->focused(id));
}

void OptionsScreens::slide(float& value, const frontend::UiKeys& held, float seconds) const {
    if (held.left == held.right) return;
    value = std::clamp(value + (held.right ? kSlideRate : -kSlideRate) * seconds, 0.0f, 1.0f);
}

void OptionsScreens::openMenu(FrontEndWindow& w, bool inRace, bool voice, bool controls) {
    frontend::Menu* menu = w.menus().find("MENU");
    if (!menu || menu->find("wheel") >= 0) return;  // made once; the window is kept
    if (inRace && !controls) w.eraseMenuItem("MENU", "control");
    // CONTROLLER reads CONTROLS; STEERING WHEEL and VOICE come in before
    // DONE, each with a bar behind it; DISPLAY (Engstrom's) after GRAPHICS,
    // not in a race, and only where the display can change.
    std::vector<std::string> captions = w.screen().menuCaptions("MENU");
    std::vector<frontend::MenuItem> items = menu->items();
    for (size_t i = 0; i < items.size() && i < captions.size(); ++i) {
        if (core::toLower(items[i].action) == "control") captions[i] = line(kControls);
    }
    const size_t at = items.empty() ? 0 : items.size() - 1;
    frontend::MenuItem wheel, voiceRow;
    wheel.action = "wheel";
    voiceRow.action = "voice";
    if (voice) {
        items.insert(items.begin() + std::ptrdiff_t(at), {wheel, voiceRow});
    } else {
        items.insert(items.begin() + std::ptrdiff_t(at), wheel);
    }
    captions.resize(std::max(captions.size(), at));
    if (voice) {
        captions.insert(captions.begin() + std::ptrdiff_t(at), {line(kSteeringWheel), line(kVoice)});
    } else {
        captions.insert(captions.begin() + std::ptrdiff_t(at), line(kSteeringWheel));
    }
    size_t display = 0;  // the DISPLAY row's place (0: none; never the first)
    if (!inRace && displayChangeable_) {
        for (size_t i = 0; i < items.size() && i < captions.size(); ++i) {
            if (core::toLower(items[i].action) != "graph") continue;
            display = i + 1;
            frontend::MenuItem row;
            row.action = "display";
            items.insert(items.begin() + std::ptrdiff_t(display), row);
            captions.insert(captions.begin() + std::ptrdiff_t(display), displayText("menu"));
            break;
        }
    }
    // TOUCH (Engstrom's) after DISPLAY, else GRAPHICS, where the screen takes
    // fingers (in a race too).
    size_t touch = 0;  // the same for TOUCH
    if (touch_) {
        for (size_t i = 0; i < items.size() && i < captions.size(); ++i) {
            const std::string a = core::toLower(items[i].action);
            if (a == "display" || (a == "graph" && (i + 1 >= items.size() || items[i + 1].action != "display")))
                touch = i + 1;
        }
        if (touch > 0 && touch < items.size()) {
            frontend::MenuItem row;
            row.action = "touch";
            items.insert(items.begin() + std::ptrdiff_t(touch), row);
            captions.insert(captions.begin() + std::ptrdiff_t(touch), touchText("menu"));
        }
    }
    w.screen().setMenuItems("MENU", captions);
    menu->setItems(items);
    if (frontend::Menu* bars = w.menus().find("BACKMENU"); bars && !bars->items().empty()) {
        std::vector<frontend::MenuItem> barItems = bars->items();
        const size_t bar = barItems.size() >= 2 ? barItems.size() - 2 : 0;
        for (int k = 0; k < (voice ? 2 : 1); ++k) {  // a bar for each row added
            w.screen().duplicateMenuItem("BACKMENU", bar);
            barItems.insert(barItems.begin() + std::ptrdiff_t(bar), barItems[bar]);
        }
        for (size_t row : {display, touch}) {
            if (row == 0 || row > barItems.size()) continue;
            const size_t from = row - 1;
            w.screen().duplicateMenuItem("BACKMENU", from);
            barItems.insert(barItems.begin() + std::ptrdiff_t(from), barItems[from]);
        }
        bars->setItems(barItems);
    }
}

void OptionsScreens::openPage(const std::string& kind, FrontEndWindow& w) {
    focus_ = std::make_unique<frontend::ButtonFocus>(w.screen().window());
    snapshot_ = options_;
    const std::string k = core::toLower(kind);
    scene::UiScreen& s = w.screen();
    if (k == "optionsaudio") {
        s.setValue("MUSIC", options_.music);
        s.setValue("SFX", options_.sfx);
        s.setValue("SPEECH", options_.speech);
        lastSfx_ = options_.sfx;
    } else if (k == "optionsgame") {
        // The vibration row never shows on PC: the front end's page has the
        // LANGUAGE row there (Engstrom's), the race's none, where AUTO-GEARS
        // and DONE meet round the end. DONE has the focus.
        const bool languageRow = !languages_.empty() && s.window().find("VIB_BUT");
        for (const assets::UiElement& e : s.window().elements) {
            if (languageRow || core::toUpper(e.id).find("VIB") == std::string::npos) continue;
            s.setVisible(e.id, false);
            focus_->setHidden(e.id, true);
        }
        if (languageRow) {
            s.setText("VIB_BUT", assets::language().label);
            language_ = assets::language().id;
        } else {
            // (The race's page has no AUTO-GEARS row: TRACK MAP is its top.)
            const std::string top = s.window().find("AUTO_BUT") ? "AUTO_BUT" : "MAP_BUT";
            focus_->setNeighbour(top, frontend::UiCode::Up, "DON_BUT");
            focus_->setNeighbour("DON_BUT", frontend::UiCode::Down, top);
        }
        focus_->focus("DON_BUT");
        steering_ = options_.steeringSensitivity;
        showGame(w);
    } else if (k == "optionsdisplay") {
        openDisplay(w);
    } else if (k == "optionstouch") {
        openTouch(w);
    } else if (k == "optionsgraphics") {
        s.setText("RESET_BUT", line(kResetToDefaults));
        detail_ = options_.trackDetail;
        showGraphics(w);
    } else if (k == "optionswheel") {
        working_ = options_;
        focus_->focus("DONE_BUT");
        showWheel(w);
    } else if (k == "optionsvoice") {
        // No voice devices in the port: None.
        const auto name = [&](const std::string& device) { return device == "none" ? line(kNone) : device; };
        s.setText("INPUT", name(options_.voiceInput));
        s.setText("OUTPUT", name(options_.voiceOutput));
    }
    showFocus(w);
}

OptionsScreens::Result OptionsScreens::stepPage(const std::string& kind, FrontEndWindow& w, frontend::UiCode code,
                                                const frontend::UiKeys& held, float seconds,
                                                frontend::UiSounds& sounds) {
    if (!focus_) return Result::None;
    if (focus_->step(code)) {
        sounds.play("SELECT");
        showFocus(w);
    }
    const std::string k = core::toLower(kind);
    if (k == "optionsaudio") return stepAudio(w, code, held, seconds, sounds);
    if (k == "optionsgame") return stepGame(w, code, held, seconds, sounds);
    if (k == "optionsgraphics") return stepGraphics(w, code, held, seconds, sounds);
    if (k == "optionsdisplay") return stepDisplay(w, code, sounds);
    if (k == "optionstouch") return stepTouch(w, code, sounds);
    if (k == "optionswheel") return stepWheel(w, code, held, seconds, sounds);
    if (k == "optionsvoice") return stepVoice(w, code, sounds);
    return Result::None;
}

OptionsScreens::Result OptionsScreens::stepAudio(FrontEndWindow& w, frontend::UiCode code, const frontend::UiKeys& held,
                                                 float seconds, frontend::UiSounds& sounds) {
    // The focused row's slider moves; every change is heard at once.
    if (focus_->focused("MUSIC_BUT")) slide(options_.music, held, seconds);
    if (focus_->focused("SFX_BUT")) slide(options_.sfx, held, seconds);
    if (focus_->focused("SPEECH_BUT")) slide(options_.speech, held, seconds);
    w.takeBarValue("MUSIC", options_.music);
    w.takeBarValue("SFX", options_.sfx);
    w.takeBarValue("SPEECH", options_.speech);
    w.screen().setValue("MUSIC", options_.music);
    w.screen().setValue("SFX", options_.sfx);
    w.screen().setValue("SPEECH", options_.speech);
    changed_();
    if (std::fabs(options_.sfx - lastSfx_) > kSfxPreviewStep) {
        sounds.play("Warning");  // at the new SFX volume
        lastSfx_ = options_.sfx;
    }
    if (code == frontend::UiCode::Back) {
        options_.music = snapshot_.music;
        options_.sfx = snapshot_.sfx;
        options_.speech = snapshot_.speech;
        changed_();
        sounds.play("CLICK");
        return Result::Back;
    }
    if (code != frontend::UiCode::Select) return Result::None;
    if (focus_->focused("DON_BUT")) {
        sounds.play("CLICK");
        return Result::Done;
    }
    // SOUNDTRACKS: its page (play::SoundtrackScreen).
    if (focus_->focused("PLAYLIST")) {
        sounds.play("CLICK");
        return Result::Songs;
    }
    return Result::None;
}

void OptionsScreens::showGame(FrontEndWindow& w) {
    scene::UiScreen& s = w.screen();
    s.setText("AUTO", yesNo(options_.autoGears));
    s.setText("MAP", yesNo(options_.trackMap && !split_));
    s.setText("UNITS", line(options_.kph ? kKph : kMph));
    s.setText("AIDS", yesNo(options_.driverAids));
    s.setText("DIFF", line(options_.aiDifficulty == 0 ? kNormal : kHard));
    s.setValue("STEERING", steering_);
    if (!languages_.empty()) s.setText("VIB", languages_[languageIndex()].name);
}

size_t OptionsScreens::languageIndex() const {
    for (size_t i = 0; i < languages_.size(); ++i) {
        if (languages_[i].id == language_) return i;
    }
    return 0;
}

OptionsScreens::Result OptionsScreens::stepGame(FrontEndWindow& w, frontend::UiCode code, const frontend::UiKeys& held,
                                                float seconds, frontend::UiSounds& sounds) {
    if (focus_->focused("SENSITIVITY_BUT")) slide(steering_, held, seconds);
    w.takeBarValue("STEERING", steering_);
    // LEFT or RIGHT flips the focused row's setting at once.
    if (code == frontend::UiCode::Left || code == frontend::UiCode::Right) {
        bool flipped = true;
        if (focus_->focused("AUTO_BUT")) {
            options_.autoGears = !options_.autoGears;
        } else if (focus_->focused("MAP_BUT") && split_) {
            sounds.play("NO");  // no map with two players
            flipped = false;
        } else if (focus_->focused("MAP_BUT")) {
            options_.trackMap = !options_.trackMap;
        } else if (focus_->focused("UNITS_BUT")) {
            options_.kph = !options_.kph;
        } else if (focus_->focused("AIDS_BUT")) {
            options_.driverAids = !options_.driverAids;
        } else if (focus_->focused("DIFF_BUT")) {
            options_.aiDifficulty = options_.aiDifficulty == 0 ? 1 : 0;
        } else if (focus_->focused("VIB_BUT") && languages_.size() > 1) {
            // The next or the previous language, round the end.
            const size_t n = languages_.size();
            const size_t i = languageIndex();
            language_ = languages_[code == frontend::UiCode::Right ? (i + 1) % n : (i + n - 1) % n].id;
        } else {
            flipped = false;
        }
        if (flipped) {
            sounds.play("CLICK");
            changed_();
        }
    }
    showGame(w);
    if (code == frontend::UiCode::Select && focus_->focused("DON_BUT")) {
        options_.steeringSensitivity = steering_;  // the slider takes effect on DONE
        if (!languages_.empty() && language_ != assets::language().id) options_.language = language_;  // as DONE
        sounds.play("CLICK");
        return Result::Done;
    }
    if (code == frontend::UiCode::Back) {
        // Everything back as it was, but the difficulty (the game's way).
        const int difficulty = options_.aiDifficulty;
        options_.autoGears = snapshot_.autoGears;
        options_.trackMap = snapshot_.trackMap;
        options_.kph = snapshot_.kph;
        options_.driverAids = snapshot_.driverAids;
        options_.steeringSensitivity = snapshot_.steeringSensitivity;
        options_.aiDifficulty = difficulty;
        changed_();
        sounds.play("CLICK");
        return Result::Back;
    }
    return Result::None;
}

// --- DISPLAY (Engstrom's) -----------------------------------------------------------

std::string OptionsScreens::displayText(const std::string& key) const {
    return assets::portText("display." + key);
}

void OptionsScreens::threeRows(FrontEndWindow& w, bool fourth) {
    scene::UiScreen& s = w.screen();
    // The GRAPHICS layout once laid out again: SHADOWS, REFLECTIONS and
    // MOTION BLUR's rows at the top (and LIGHT FLARES' with `fourth`), DONE
    // under them; the other rows off the screen.
    if (const assets::UiElement* top = s.window().find("BRIGHT_BUT"); top && top->y < 1.0f) {
        s.moveElements(0.19f, 0.34f, 2.0f);  // BRIGHTNESS, TRACK DETAIL
        if (fourth) {
            s.moveElements(0.66f, 0.78f, 2.0f);     // DEPTH OF FIELD, RESET TO DEFAULTS
            s.moveElements(0.34f, 0.66f, -0.154f);  // the four rows up
            s.moveElements(0.78f, 0.85f, -0.28f);   // DONE under them
        } else {
            s.moveElements(0.58f, 0.78f, 2.0f);     // LIGHT FLARES, DEPTH OF FIELD, RESET TO DEFAULTS
            s.moveElements(0.34f, 0.58f, -0.154f);  // the three rows up
            s.moveElements(0.78f, 0.85f, -0.36f);   // DONE under them
        }
    }
    for (const char* id : {"BRIGHT_BUT", "DETAIL_BUT", "DOF_BUT", "RESET_BUT"}) focus_->setHidden(id, true);
    if (!fourth) focus_->setHidden("GLOW_BUT", true);
    const char* last = fourth ? "GLOW_BUT" : "MOBLUR_BUT";
    using C = frontend::UiCode;
    focus_->setNeighbour("SHADOWS_BUT", C::Up, "DONE_BUT");
    focus_->setNeighbour(last, C::Down, "DONE_BUT");
    focus_->setNeighbour("DONE_BUT", C::Up, last);
    focus_->setNeighbour("DONE_BUT", C::Down, "SHADOWS_BUT");
    focus_->focus("DONE_BUT");
}

void OptionsScreens::openDisplay(FrontEndWindow& w) {
    scene::UiScreen& s = w.screen();
    // RESOLUTION, DISPLAY, WIDESCREEN and ANTI-ALIASING.
    threeRows(w, true);
    s.setText("TITLE", displayText("title"));
    s.setText("SHADOWS_BUT", displayText("resolution"));
    s.setText("REFLECTION_BUT", displayText("mode"));
    s.setText("MOBLUR_BUT", displayText("widescreen"));
    s.setText("GLOW_BUT", displayText("antialiasing"));
    // The sizes that fit the desktop, and the desktop's own.
    resolutions_.clear();
    for (const core::GameFiles::ConfigText& file : core::GameFiles::readConfigLayers("display.toml")) {
        try {
            const toml::table t = core::parseConfig(file.text, file.source);
            if (const toml::node* list = t.get("resolutions")) {
                resolutions_.clear();
                for (const std::string& r : core::configList(*list)) {
                    int width = 0, height = 0;
                    if (std::sscanf(r.c_str(), "%dx%d", &width, &height) != 2 || width <= 0 || height <= 0) continue;
                    if (desktopWidth_ > 0 && (width > desktopWidth_ || height > desktopHeight_)) continue;
                    resolutions_.emplace_back(width, height);
                }
            }
        } catch (const std::exception& e) {
            core::logWarning(e.what());
        }
    }
    const auto add = [&](int width, int height) {
        if (width <= 0 || height <= 0) return;
        if (std::find(resolutions_.begin(), resolutions_.end(), std::make_pair(width, height)) == resolutions_.end())
            resolutions_.emplace_back(width, height);
    };
    add(desktopWidth_, desktopHeight_);
    const int width = options_.windowWidth > 0 ? options_.windowWidth : 1280;
    const int height = options_.windowHeight > 0 ? options_.windowHeight : 720;
    add(width, height);
    std::sort(resolutions_.begin(), resolutions_.end());
    resolution_ = size_t(std::find(resolutions_.begin(), resolutions_.end(), std::make_pair(width, height)) -
                         resolutions_.begin());
    fullscreen_ = options_.fullscreen;
    widescreen_ = options_.widescreen;
    antialiasing_ = options_.antialiasing;
    showDisplay(w);
}

void OptionsScreens::showDisplay(FrontEndWindow& w) {
    scene::UiScreen& s = w.screen();
    // Full screen is the desktop's size.
    std::pair<int, int> size = resolution_ < resolutions_.size() ? resolutions_[resolution_] : std::make_pair(0, 0);
    if (fullscreen_ && desktopWidth_ > 0) size = {desktopWidth_, desktopHeight_};
    char text[32];
    std::snprintf(text, sizeof text, "%d X %d", size.first, size.second);
    s.setText("SHADOWS", text);
    s.setText("REFLECTION", displayText(fullscreen_ ? "fullscreen" : "window"));
    s.setText("MOBLUR", yesNo(widescreen_));
    // OFF in the game's word, else the samples.
    s.setText("GLOW", antialiasing_ > 1 ? std::to_string(antialiasing_) + "X" : line(kReflectionNames));
    showFocus(w);
}

OptionsScreens::Result OptionsScreens::stepDisplay(FrontEndWindow& w, frontend::UiCode code,
                                                   frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (code == C::Left || code == C::Right) {
        const bool right = code == C::Right;
        if (focus_->focused("SHADOWS_BUT")) {
            // A window's size; full screen keeps the desktop's.
            if (fullscreen_ || resolutions_.empty()) {
                sounds.play("NO");
            } else {
                resolution_ = (resolution_ + (right ? 1 : resolutions_.size() - 1)) % resolutions_.size();
                sounds.play("CLICK");
            }
        } else if (focus_->focused("REFLECTION_BUT")) {
            fullscreen_ = !fullscreen_;
            sounds.play("CLICK");
        } else if (focus_->focused("MOBLUR_BUT")) {
            widescreen_ = !widescreen_;
            sounds.play("CLICK");
        } else if (focus_->focused("GLOW_BUT")) {
            static constexpr int kSamples[] = {0, 2, 4, 8};
            size_t i = 0;
            while (i < 4 && kSamples[i] < antialiasing_) ++i;
            antialiasing_ = kSamples[(i % 4 + (right ? 1 : 3)) % 4];
            sounds.play("CLICK");
        }
    }
    showDisplay(w);
    if (code == C::Select && focus_->focused("DONE_BUT")) {
        sounds.play("CLICK");
        const game::Options before = options_;
        if (resolution_ < resolutions_.size()) {
            options_.windowWidth = resolutions_[resolution_].first;
            options_.windowHeight = resolutions_[resolution_].second;
        }
        options_.fullscreen = fullscreen_;
        options_.widescreen = widescreen_;
        options_.antialiasing = antialiasing_;  // (from the next frame: no window to make again)
        displayChanged_ = before.windowWidth != options_.windowWidth || before.windowHeight != options_.windowHeight ||
                          before.fullscreen != options_.fullscreen || before.widescreen != options_.widescreen;
        return Result::Done;
    }
    if (code == C::Back) return Result::Back;
    return Result::None;
}

// --- TOUCH (Engstrom's) -------------------------------------------------------------

namespace {
const std::vector<std::string> kTouchStyles = {"juiced", "neon", "tuner"};
const std::vector<std::string> kTouchSteerings = {"tilt", "pad", "buttons"};

// The next name in `names` after `now` (the first for one not there).
std::string cycle(const std::vector<std::string>& names, const std::string& now, bool right) {
    const auto it = std::find(names.begin(), names.end(), now);
    const size_t i = it == names.end() ? 0 : size_t(it - names.begin());
    return names[(i + (right ? 1 : names.size() - 1)) % names.size()];
}
} // namespace

std::string OptionsScreens::touchText(const std::string& key) const {
    return assets::portText("touch." + key);
}

void OptionsScreens::openTouch(FrontEndWindow& w) {
    // KEY STYLE, STEERING and TOUCH KEYS; DONE keeps them, BACK not.
    threeRows(w);
    scene::UiScreen& s = w.screen();
    s.setText("TITLE", touchText("title"));
    s.setText("SHADOWS_BUT", touchText("style"));
    s.setText("REFLECTION_BUT", touchText("steering"));
    s.setText("MOBLUR_BUT", touchText("keys"));
    touchStyle_ = options_.touchStyle;
    touchSteering_ = options_.touchSteering;
    touchKeys_ = options_.touchKeys;
    showTouch(w);
}

void OptionsScreens::showTouch(FrontEndWindow& w) {
    scene::UiScreen& s = w.screen();
    s.setText("SHADOWS", touchText("style." + touchStyle_));
    s.setText("REFLECTION", touchText("steering." + touchSteering_));
    s.setText("MOBLUR", yesNo(touchKeys_));
    showFocus(w);
}

OptionsScreens::Result OptionsScreens::stepTouch(FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (code == C::Left || code == C::Right) {
        const bool right = code == C::Right;
        if (focus_->focused("SHADOWS_BUT")) {
            touchStyle_ = cycle(kTouchStyles, touchStyle_, right);
            sounds.play("CLICK");
        } else if (focus_->focused("REFLECTION_BUT")) {
            touchSteering_ = cycle(kTouchSteerings, touchSteering_, right);
            sounds.play("CLICK");
        } else if (focus_->focused("MOBLUR_BUT")) {
            touchKeys_ = !touchKeys_;
            sounds.play("CLICK");
        }
    }
    showTouch(w);
    if (code == C::Select && focus_->focused("DONE_BUT")) {
        sounds.play("CLICK");
        options_.touchStyle = touchStyle_;
        options_.touchSteering = touchSteering_;
        options_.touchKeys = touchKeys_;
        if (changed_) changed_();
        return Result::Done;
    }
    if (code == C::Back) return Result::Back;
    return Result::None;
}

void OptionsScreens::showGraphics(FrontEndWindow& w) {
    scene::UiScreen& s = w.screen();
    s.setValue("BRIGHT", options_.brightness);
    s.setValue("DETAIL", detail_);
    s.setText("SHADOWS", yesNo(options_.shadows));
    s.setText("REFLECTION", line(kReflectionNames + size_t(std::clamp(options_.reflections, 0, 3))));
    s.setText("MOBLUR", yesNo(options_.motionBlur));
    s.setText("GLOW", yesNo(options_.lightFlares));
    s.setText("DOF", yesNo(options_.depthOfField));
}

OptionsScreens::Result OptionsScreens::stepGraphics(FrontEndWindow& w, frontend::UiCode code,
                                                    const frontend::UiKeys& held, float seconds,
                                                    frontend::UiSounds& sounds) {
    // BRIGHTNESS is live; TRACK DETAIL waits for DONE.
    if (focus_->focused("BRIGHT_BUT")) slide(options_.brightness, held, seconds);
    if (focus_->focused("DETAIL_BUT")) slide(detail_, held, seconds);
    w.takeBarValue("BRIGHT", options_.brightness);
    w.takeBarValue("DETAIL", detail_);
    if (code == frontend::UiCode::Left || code == frontend::UiCode::Right) {
        bool changed = true;
        if (focus_->focused("SHADOWS_BUT")) {
            options_.shadows = !options_.shadows;
        } else if (focus_->focused("REFLECTION_BUT")) {
            // The one row where the direction counts; it wraps.
            options_.reflections = (options_.reflections + (code == frontend::UiCode::Right ? 1 : 3)) % 4;
        } else if (focus_->focused("MOBLUR_BUT")) {
            options_.motionBlur = !options_.motionBlur;
        } else if (focus_->focused("GLOW_BUT")) {
            options_.lightFlares = !options_.lightFlares;
        } else if (focus_->focused("DOF_BUT")) {
            options_.depthOfField = !options_.depthOfField;
        } else {
            changed = false;
        }
        if (changed) {
            sounds.play("CLICK");
            changed_();
        }
    }
    if (code == frontend::UiCode::Select && focus_->focused("RESET_BUT")) {
        // The defaults (the game picks them by the graphics card).
        const game::Options defaults;
        options_.brightness = defaults.brightness;
        options_.trackDetail = detail_ = defaults.trackDetail;
        options_.shadows = defaults.shadows;
        options_.reflections = defaults.reflections;
        options_.motionBlur = defaults.motionBlur;
        options_.lightFlares = defaults.lightFlares;
        options_.depthOfField = defaults.depthOfField;
        sounds.play("CLICK");
        changed_();
    }
    showGraphics(w);
    if (code == frontend::UiCode::Select && focus_->focused("DONE_BUT")) {
        options_.trackDetail = detail_;
        sounds.play("CLICK");
        return Result::Done;
    }
    if (code == frontend::UiCode::Back) {
        options_.brightness = snapshot_.brightness;
        options_.trackDetail = snapshot_.trackDetail;
        options_.shadows = snapshot_.shadows;
        options_.reflections = snapshot_.reflections;
        options_.motionBlur = snapshot_.motionBlur;
        options_.lightFlares = snapshot_.lightFlares;
        options_.depthOfField = snapshot_.depthOfField;
        changed_();
        sounds.play("CLICK");
        return Result::Back;
    }
    return Result::None;
}

void OptionsScreens::showWheel(FrontEndWindow& w) {
    scene::UiScreen& s = w.screen();
    const auto tick = [&](const char* id, bool on) { s.setTexture(id, on ? "UI_TICKBOX_YES" : "UI_TICKBOX_NO"); };
    tick("TICK_STEERINGWHEEL", working_.useWheel);
    tick("TICK_SPEED", working_.speedDependentSteering);
    tick("TICK_FORCE", working_.forceFeedback);
    s.setValue("STRENGTH", working_.forceFeedbackStrength);
    s.setValue("SENSITIVITY", working_.steeringSensitivity);
}

OptionsScreens::Result OptionsScreens::stepWheel(FrontEndWindow& w, frontend::UiCode code, const frontend::UiKeys& held,
                                                 float seconds, frontend::UiSounds& sounds) {
    // Everything here is a working copy until DONE; BACK leaves it.
    if (focus_->focused("STRENGTH_BUT")) slide(working_.forceFeedbackStrength, held, seconds);
    if (focus_->focused("SENSITIVITY_BUT")) slide(working_.steeringSensitivity, held, seconds);
    w.takeBarValue("STRENGTH", working_.forceFeedbackStrength);
    w.takeBarValue("SENSITIVITY", working_.steeringSensitivity);
    if (code == frontend::UiCode::Select) {
        if (focus_->focused("STEERINGWHEEL_BUT")) working_.useWheel = !working_.useWheel;
        if (focus_->focused("SPEEDSENSITIVE_BUT")) working_.speedDependentSteering = !working_.speedDependentSteering;
        if (focus_->focused("FORCE_BUT")) working_.forceFeedback = !working_.forceFeedback;
        sounds.play("CLICK");
        if (focus_->focused("DONE_BUT")) {
            options_.useWheel = working_.useWheel;
            options_.speedDependentSteering = working_.speedDependentSteering;
            options_.forceFeedback = working_.forceFeedback;
            options_.forceFeedbackStrength = working_.forceFeedbackStrength;
            options_.steeringSensitivity = working_.steeringSensitivity;
            changed_();
            return Result::Done;
        }
    }
    showWheel(w);
    if (code == frontend::UiCode::Back) {
        sounds.play("CLICK");
        return Result::Back;
    }
    return Result::None;
}

OptionsScreens::Result OptionsScreens::stepVoice(FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds) {
    (void)w;
    if (code == frontend::UiCode::Select && focus_->focused("DON_BUT")) {
        sounds.play("CLICK");
        return Result::Done;
    }
    if (code == frontend::UiCode::Back) {
        sounds.play("CLICK");
        return Result::Back;
    }
    return Result::None;
}

} // namespace play
