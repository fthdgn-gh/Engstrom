#include "play/controls_screen.h"

#include "assets/frontend/languages.h"
#include "assets/frontend/ui_window.h"
#include "core/config_file.h"
#include "core/log.h"
#include "core/text.h"
#include "input/actions.h"
#include "play/controls_preset.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

namespace play {

namespace {

constexpr size_t kDone = 552, kResetToDefaults = 1609;  // english.txt lines
constexpr char kMap[] = "DRIVER1";
constexpr float kAxisPress = 0.6f, kAxisRest = 0.3f;  // a stick counts once past this, from inside that
constexpr float kWaitLimit = 8.0f;                    // s a wait for a press lasts

// The page's layout inside the window's empty frame (TEXTURED_SURFACE,
// 0.151 0.208 0.695 0.609), in the wheel page's fonts and colours.
constexpr float kLabelX = 0.17f, kKeyX = 0.45f, kPadX = 0.66f;
constexpr float kPresetY = 0.215f, kReverseY = 0.249f, kHeadY = 0.288f, kFirstRowY = 0.322f, kRowStep = 0.0325f;
constexpr float kRowHeight = 0.032f;
constexpr size_t kYes = 105, kNo = 106;  // english.txt lines

std::string element(const std::string& type, const std::string& id, float x, float y, float width,
                    const std::string& font, const std::string& highFont) {
    std::ostringstream s;
    s << "Begin" << type << " " << id << " " << x << " " << y << " " << width << " " << kRowHeight << "\n"
      << "Colour 0 0 0 0\nFont " << font << "\nHighFont " << highFont << "\nAlign Left\nEnd" << type << "\n";
    return s.str();
}

std::string rowId(const char* what, size_t row) {
    return std::string("CTL_") + what + std::to_string(row);
}

} // namespace

ControlsScreen::ControlsScreen(core::GameFiles& files, PlayerControls& controls, const platform::Devices& devices,
                               const std::vector<std::string>& strings)
    : files_(files), controls_(controls), devices_(devices), strings_(strings), presets_(controlsPresets()) {
    readText(strings);
}

void ControlsScreen::readText(const std::vector<std::string>& strings) {
    strings_ = strings;
    rows_.clear();
    // The rows and the page's own words (config/controls.toml).
    std::map<std::string, input::ActionLabel> labels;
    // The game's names for the controls, in the language (English's if it has none).
    auto text = files_.read("controls_dx9_" + assets::language().letter + ".txt");
    if (!text) text = files_.read("controls_dx9_e.txt");
    if (text) labels = input::parseActionLabels({text->begin(), text->end()});
    if (auto data = core::GameFiles::readConfig("controls.toml")) {
        try {
            const toml::table config = core::parseConfig({data->begin(), data->end()}, "controls.toml");
            if (const toml::array* rows = config["rows"].as_array()) {
                for (const toml::node& n : *rows) {
                    const toml::table* t = n.as_table();
                    if (!t) continue;
                    Row row;
                    row.action = t->get("action") ? core::configText(*t->get("action")) : std::string();
                    const std::string half = t->get("half") ? core::configText(*t->get("half")) : std::string();
                    row.half = half == "negative" ? -1 : half == "positive" ? 1 : 0;
                    row.label = core::toUpper(t->get("label") ? core::configText(*t->get("label")) : row.action);
                    // The game's name for it, in its own language, where it has
                    // one (the controls files are Latin-1).
                    if (auto it = labels.find(row.action); it != labels.end()) {
                        const std::string& own = row.half > 0 ? it->second.control2 : it->second.control;
                        if (!own.empty()) row.label = core::latin1ToUtf8(own, true);
                    }
                    // A language of a mod's names them in its strings.toml.
                    if (assets::language().added) {
                        row.label = assets::portText("control." + row.action + (row.half > 0 ? ".2" : ""), row.label);
                    }
                    if (!row.action.empty()) rows_.push_back(row);
                }
            }
            // The page's own words (config/strings.toml "controls.<key>").
            const auto text = [&](const char* key, std::string& out) {
                out = assets::portText(std::string("controls.") + key, out);
            };
            text("preset", presetText_);
            text("brake_reverses", reverseText_);
            text("keyboard", keyboardText_);
            text("pad", padText_);
            text("none", noneText_);
            text("press_key", pressKeyText_);
            text("press_pad", pressPadText_);
        } catch (const std::exception& e) {
            core::logWarning(e.what());
        }
    }
    if (rows_.empty()) core::logWarning("controls.toml: no rows; the CONTROLS page is empty");
}

void ControlsScreen::load(const std::string& preset, std::vector<input::Binding>& out) const {
    // DRIVER1's bindings as the preset has them, the game's maps of it
    // together (keyboard and game devices from controls_dx9, pads from
    // controls_xbox).
    const std::vector<input::ActionMap> maps = controls_.load(files_, preset);
    out.clear();
    for (const input::ActionMap& m : maps) {
        if (m.name == kMap) out.insert(out.end(), m.bindings.begin(), m.bindings.end());
    }
}

int ControlsScreen::presetIndex() const {
    for (size_t i = 0; i < presets_.size(); ++i) {
        if (presets_[i].name == preset_) return int(i);
    }
    return 0;
}

void ControlsScreen::open(FrontEndWindow& w) {
    preset_ = presets_[0].name;
    const std::string chosen = controls_.choice().preset;
    for (const ControlsPreset& p : presets_) {
        if (p.name == chosen) preset_ = p.name;
    }
    load(preset_, bindings_);
    load(presets_[0].name, defaults_);  // the game's own (CLASSIC)
    brakeReverses_ = controls_.brakeReverses();
    focus_ = -2;
    column_ = keyboardMine() ? Column::Keyboard : Column::Pad;
    capturing_ = false;
    scene::UiScreen& s = w.screen();
    if (!s.has("CTL_DONE")) {  // the window is kept: made once
        const std::string font = "concielian12 255 255 255 255", high = "concielian12 255 0 180 255";
        const std::string head = "concielian12 255 232 106 23";
        std::string ui = "[BeginUI]\n";
        // (The values in the pad's column: the labels are long in some languages.)
        ui += element("Text", "CTL_PRESET_L", kLabelX, kPresetY, 0.27f, font, font);
        ui += element("Button", "CTL_PRESET", kPadX, kPresetY, 0.18f, font, high);
        ui += element("Text", "CTL_REVERSE_L", kLabelX, kReverseY, 0.48f, font, font);
        ui += element("Button", "CTL_REVERSE", kPadX, kReverseY, 0.18f, font, high);
        ui += element("Text", "CTL_HEAD_KEY", kKeyX, kHeadY, 0.2f, head, head);
        ui += element("Text", "CTL_HEAD_PAD", kPadX, kHeadY, 0.18f, head, head);
        ui += element("Text", "CTL_PROMPT", 0.45f, 0.117f, 0.46f, font, font);
        for (size_t r = 0; r < rows_.size(); ++r) {
            const float y = kFirstRowY + kRowStep * float(r);
            ui += element("Text", rowId("L", r), kLabelX, y, 0.27f, font, font);
            ui += element("Button", rowId("K", r), kKeyX, y, 0.2f, font, high);
            ui += element("Button", rowId("P", r), kPadX, y, 0.18f, font, high);
        }
        const float y = kFirstRowY + kRowStep * float(rows_.size()) + 0.01f;
        ui += element("Button", "CTL_RESET", kLabelX, y, 0.5f, font, high);
        ui += element("Button", "CTL_DONE", kLabelX, y + kRowStep, 0.5f, font, high);
        ui += "[EndUI]\n";
        for (const assets::UiElement& e : assets::parseUiWindow(ui, "controls page").elements) s.addElement(e);
    }
    show(w);
}

ControlsScreen::Cell ControlsScreen::cell(const Row& row, Column column) const {
    const auto pad = [](const input::Control& c) {
        return c.kind == input::Control::Kind::GamepadAxis || c.kind == input::Control::Kind::GamepadButton;
    };
    const auto key = [](const input::Control& c) { return c.kind == input::Control::Kind::Key; };
    for (size_t i = 0; i < bindings_.size(); ++i) {
        const input::Binding& b = bindings_[i];
        if (b.action != row.action) continue;
        const bool mine = column == Column::Keyboard ? key(b.control) : pad(b.control);
        if (!mine) continue;
        if (row.half != 0) {
            // A pair of controls (one each way), or a whole axis.
            if (b.control2.valid()) return {int(i), row.half > 0};
            if (b.control.kind == input::Control::Kind::GamepadAxis && (b.sign == 0 || b.sign == row.half))
                return {int(i), false};
            continue;
        }
        if (!b.control2.valid()) return {int(i), false};
    }
    return {};
}

platform::GamepadFamily ControlsScreen::family() const {
    const size_t pad = seat_ && seat_->gamepad > 0 ? size_t(seat_->gamepad) : 0;
    return pad < devices_.gamepads.size() ? devices_.gamepads[pad].family : platform::GamepadFamily::Letters;
}

std::string ControlsScreen::cellText(const Row& row, Column column) const {
    const Cell c = cell(row, column);
    if (c.binding < 0) return noneText_;
    const input::Binding& b = bindings_[size_t(c.binding)];
    const input::Control& control = c.second ? b.control2 : b.control;
    // A whole axis on a row of one side: that side of it.
    const int sign = b.sign != 0 ? b.sign : (b.control2.valid() ? 0 : row.half);
    const std::string name = input::displayName(control, family(), sign);
    return name.empty() ? noneText_ : name;
}

void ControlsScreen::show(FrontEndWindow& w) {
    scene::UiScreen& s = w.screen();
    s.setText("CTL_PRESET_L", presetText_);
    s.setText("CTL_PRESET", presets_[size_t(presetIndex())].label);
    s.setHighlighted("CTL_PRESET", focus_ == -2);
    s.setText("CTL_REVERSE_L", reverseText_);
    const size_t yesNo = brakeReverses_ ? kYes : kNo;
    s.setText("CTL_REVERSE", yesNo < strings_.size() ? strings_[yesNo] : (brakeReverses_ ? "YES" : "NO"));
    s.setHighlighted("CTL_REVERSE", focus_ == -1);
    s.setText("CTL_HEAD_KEY", keyboardText_);
    s.setText("CTL_HEAD_PAD", padText_);
    s.setText("CTL_PROMPT", capturing_ ? (column_ == Column::Keyboard ? pressKeyText_ : pressPadText_) : "");
    for (size_t r = 0; r < rows_.size(); ++r) {
        s.setText(rowId("L", r), rows_[r].label);
        const bool here = int(r) == focus_;
        for (Column c : {Column::Keyboard, Column::Pad}) {
            const std::string id = rowId(c == Column::Keyboard ? "K" : "P", r);
            const bool waiting = capturing_ && here && column_ == c;
            s.setText(id, waiting ? "..." : cellText(rows_[r], c));
            s.setHighlighted(id, here && column_ == c);
        }
    }
    s.setText("CTL_RESET", kResetToDefaults < strings_.size() ? strings_[kResetToDefaults] : "RESET TO DEFAULTS");
    s.setText("CTL_DONE", kDone < strings_.size() ? strings_[kDone] : "DONE");
    s.setHighlighted("CTL_RESET", focus_ == int(rows_.size()));
    s.setHighlighted("CTL_DONE", focus_ == int(rows_.size()) + 1);
}

void ControlsScreen::startCapture() {
    capturing_ = true;
    captureTime_ = 0;
    // What is held now (the SELECT that started it) counts only once let go.
    heldKeys_.clear();
    heldButtons_.clear();
    restAxes_.clear();
    for (size_t k = 0; k < devices_.keys.size(); ++k) {
        if (devices_.keys[k]) heldKeys_.insert(int(k));
    }
    for (size_t p = 0; p < devices_.gamepads.size(); ++p) {
        const platform::Gamepad& pad = devices_.gamepads[p];
        for (size_t b = 0; b < pad.buttons.size(); ++b) {
            if (pad.buttons[b]) heldButtons_.insert({p, int(b)});
        }
        restAxes_.push_back(pad.axes);
    }
}

bool ControlsScreen::capture(input::Control& got, int& sign) {
    using K = input::Control::Kind;
    for (auto it = heldKeys_.begin(); it != heldKeys_.end();) {
        it = devices_.keys[size_t(*it)] ? std::next(it) : heldKeys_.erase(it);
    }
    sign = 0;
    if (column_ == Column::Keyboard) {
        if (seat_ && !seat_->keyboard) return false;  // not this player's
        for (size_t k = 0; k < devices_.keys.size(); ++k) {
            if (!devices_.keys[k] || heldKeys_.count(int(k))) continue;
            const input::Control c{K::Key, int(k)};
            if (input::controlName(c).empty()) continue;  // a key the controls files cannot name
            got = c;
            return true;
        }
        return false;
    }
    const bool steering = rows_[size_t(focus_)].half != 0;
    for (size_t p = 0; p < devices_.gamepads.size(); ++p) {
        if (seat_ && int(p) != seat_->gamepad) continue;  // another player's pad
        const platform::Gamepad& pad = devices_.gamepads[p];
        for (size_t b = 0; b < pad.buttons.size(); ++b) {
            if (!pad.buttons[b]) {
                heldButtons_.erase({p, int(b)});
            } else if (!heldButtons_.count({p, int(b)})) {
                got = {K::GamepadButton, int(b)};
                return true;
            }
        }
        for (size_t a = 0; a < pad.axes.size(); ++a) {
            const float rest = p < restAxes_.size() ? std::fabs(restAxes_[p][a]) : 0.0f;
            if (std::fabs(pad.axes[a]) < kAxisPress || rest > kAxisRest) {
                if (p < restAxes_.size() && std::fabs(pad.axes[a]) < kAxisRest) restAxes_[p][a] = 0.0f;
                continue;
            }
            const bool trigger =
                a == size_t(platform::GamepadAxis::LeftTrigger) || a == size_t(platform::GamepadAxis::RightTrigger);
            if (steering && trigger) continue;  // steering takes a stick
            got = {K::GamepadAxis, int(a)};
            // A stick one way for a one-way action; steering takes the whole axis.
            sign = trigger || steering ? 0 : (pad.axes[a] < 0.0f ? -1 : 1);
            return true;
        }
    }
    return false;
}

void ControlsScreen::assign(const input::Control& control, int sign) {
    const Row& row = rows_[size_t(focus_)];
    const Cell c = cell(row, column_);
    // On a steering row a key or button makes a pair (one each way, ramped
    // as the action's other pair: the keyboard's Attack and Decay); a stick
    // takes the whole axis.
    const bool button = control.kind != input::Control::Kind::GamepadAxis;
    const auto asPair = [&](input::Binding& b) {
        for (const input::Binding& other : bindings_) {
            if (other.action == row.action && other.control2.valid() && &other != &b) {
                b.attack = other.attack;
                b.decay = other.decay;
                return;
            }
        }
    };
    if (c.binding >= 0) {
        input::Binding& b = bindings_[size_t(c.binding)];
        if (row.half != 0 && button && b.control2.valid()) {
            (c.second ? b.control2 : b.control) = control;  // the pair keeps its other side
        } else if (row.half != 0 && button) {
            b.control = b.control2 = control;  // a stick becomes a pair, both ways for now
            b.sign = 0;
            asPair(b);
        } else {
            b.control = control;
            b.control2 = {};
            b.sign = sign;
            if (row.half != 0) b.attack = b.decay = 0;  // a pair becomes a stick
        }
        release(control, sign, size_t(c.binding));
        return;
    }
    // None yet: a new binding like the action's others (its type, one-shot).
    input::Binding b;
    b.action = row.action;
    for (const input::Binding& other : bindings_) {
        if (other.action != row.action) continue;
        b.analogue = other.analogue;
        b.oneShot = other.oneShot;
        break;
    }
    b.control = control;
    b.sign = sign;
    if (row.half != 0 && button) {
        b.control2 = control;  // a pair, both ways for now
        asPair(b);
    }
    bindings_.push_back(b);
    release(control, sign, bindings_.size() - 1);
}

void ControlsScreen::release(const input::Control& control, int sign, size_t kept) {
    // A control on one field only: every other driving binding that had it
    // goes (on the page or not: the camera pan, the crew orders), its field
    // left empty; save() writes an action left with none as unbound. A stick's direction clashes with itself and
    // with the whole axis. A pair (the steering keys) has no empty side in
    // the controls files: a key taken from it takes the pair, both its
    // fields empty.
    const auto clashes = [&](const input::Control& other, int otherSign) {
        return other.kind == control.kind && other.index == control.index &&
               (control.kind != input::Control::Kind::GamepadAxis || sign == 0 || otherSign == 0 || sign == otherSign);
    };
    for (size_t i = bindings_.size(); i-- > 0;) {
        const input::Binding& b = bindings_[i];
        if (i == kept) continue;
        if (clashes(b.control, b.sign) || (b.control2.valid() && clashes(b.control2, b.sign))) {
            bindings_.erase(bindings_.begin() + std::ptrdiff_t(i));
        }
    }
}

bool ControlsScreen::save() const {
    // The user's file: its other maps and actions as they were, the rows'
    // actions with every binding they now have (the user's bindings of an
    // action replace the game's: input::applyUserControls).
    input::ControlsChoice kept = controls_.choice();
    kept.preset = preset_;
    kept.brakeReverses = brakeReverses_;
    if (preset_ != kCustomPreset) return controls_.save(kept);  // CUSTOM's bindings as they were
    std::vector<input::ActionMap> user = kept.hasCustom ? kept.custom : std::vector<input::ActionMap>{};
    // The page's actions, and any other the preset it started from changed
    // (MODERN moves the crew orders off WASD).
    const auto same = [](const input::Binding& a, const input::Binding& b) {
        return a.control.kind == b.control.kind && a.control.index == b.control.index &&
               a.control2.kind == b.control2.kind && a.control2.index == b.control2.index && a.sign == b.sign;
    };
    const auto changed = [&](const std::string& action) {
        std::vector<const input::Binding*> now, game;
        for (const input::Binding& b : bindings_) {
            if (b.action == action) now.push_back(&b);
        }
        for (const input::Binding& b : defaults_) {
            if (b.action == action) game.push_back(&b);
        }
        if (now.size() != game.size()) return true;
        for (size_t i = 0; i < now.size(); ++i) {
            if (!same(*now[i], *game[i])) return true;
        }
        return false;
    };
    const auto onPage = [&](const std::string& action) {
        for (const Row& r : rows_) {
            if (r.action == action) return true;
        }
        return changed(action);
    };
    input::ActionMap* driver = nullptr;
    for (input::ActionMap& m : user) {
        if (m.name != kMap) continue;
        m.bindings.erase(std::remove_if(m.bindings.begin(), m.bindings.end(),
                                        [&](const input::Binding& b) { return onPage(b.action); }),
                         m.bindings.end());
        if (!driver) driver = &m;
    }
    if (!driver) {
        user.push_back({kMap, {}, {}});
        driver = &user.back();
    }
    for (const input::Binding& b : bindings_) {
        if (onPage(b.action)) driver->bindings.push_back(b);
    }
    // An action the game binds that now has none (a preset's `ACTION = []`,
    // or a row whose control was taken): written unbound, or the game's
    // bindings would come back.
    for (input::ActionMap& m : user) {
        if (m.name != kMap) continue;
        m.cleared.erase(std::remove_if(m.cleared.begin(), m.cleared.end(),
                                       [&](const std::string& action) { return onPage(action); }),
                        m.cleared.end());
    }
    for (const input::Binding& g : defaults_) {
        const bool bound = std::any_of(bindings_.begin(), bindings_.end(),
                                       [&](const input::Binding& b) { return b.action == g.action; });
        if (!bound && onPage(g.action) &&
            std::find(driver->cleared.begin(), driver->cleared.end(), g.action) == driver->cleared.end()) {
            driver->cleared.push_back(g.action);
        }
    }
    kept.hasCustom = true;
    kept.custom = std::move(user);
    return controls_.save(kept);
}

bool ControlsScreen::point(FrontEndWindow& w, const std::string& button, bool activate, frontend::UiSounds& sounds) {
    if (capturing_) {
        if (!activate) return false;
        capturing_ = false;  // (as ESC)
        sounds.play("CLICK");
        show(w);
        return true;
    }
    int focus = 0;
    Column column = column_;
    if (button == "CTL_PRESET") {
        focus = -2;
    } else if (button == "CTL_REVERSE") {
        focus = -1;
    } else if (button == "CTL_RESET") {
        focus = int(rows_.size());
    } else if (button == "CTL_DONE") {
        focus = int(rows_.size()) + 1;
    } else {
        bool found = false;
        for (size_t r = 0; r < rows_.size() && !found; ++r) {
            for (Column c : {Column::Keyboard, Column::Pad}) {
                if (button != rowId(c == Column::Keyboard ? "K" : "P", r)) continue;
                if (c == Column::Keyboard && !keyboardMine()) return false;  // not this player's keys
                focus = int(r), column = c, found = true;
                break;
            }
        }
        if (!found) return false;
    }
    const bool onRow = focus >= 0 && focus < int(rows_.size());
    if (focus != focus_ || (onRow && column != column_)) {
        focus_ = focus;
        if (onRow) column_ = column;
        if (!activate) sounds.play("SELECT");
        show(w);
    } else if (!activate) {
        return false;
    }
    if (activate) pointed_ = focus == -2 ? frontend::UiCode::Right : frontend::UiCode::Select;
    return true;
}

ControlsScreen::Result ControlsScreen::step(FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds,
                                            float seconds) {
    using frontend::UiCode;
    if (code == UiCode::None) code = pointed_;
    pointed_ = UiCode::None;
    if (capturing_) {
        // Waiting for a press: the menu keys are the player's to bind; ESC
        // (or the wait running out) gives up.
        captureTime_ += seconds;
        input::Control got;
        int sign = 0;
        const bool escape =
            devices_.keys[size_t(platform::Key::Escape)] && !heldKeys_.count(int(platform::Key::Escape));
        if (escape || captureTime_ > kWaitLimit) {
            capturing_ = false;
            sounds.play("CLICK");
        } else if (capture(got, sign)) {
            assign(got, sign);
            preset_ = kCustomPreset;  // a change makes it the player's own
            capturing_ = false;
            sounds.play("CLICK");
        }
        if (!capturing_) show(w);
        return Result::None;
    }
    // The rows: the preset (-2), HOLD BRAKE TO REVERSE (-1), the actions,
    // RESET TO DEFAULTS, DONE.
    const int count = int(rows_.size()) + 4;
    const bool onRow = focus_ >= 0 && focus_ < int(rows_.size());
    switch (code) {
        case UiCode::Up:
        case UiCode::Down:
            focus_ = (focus_ + 2 + (code == UiCode::Down ? 1 : count - 1)) % count - 2;
            sounds.play("SELECT");
            show(w);
            break;
        case UiCode::Left:
        case UiCode::Right:
            if (focus_ == -2) {
                // Another preset: its bindings on show, and its HOLD BRAKE TO
                // REVERSE. CUSTOM without a file of its own starts from what
                // was on show.
                const int n = int(presets_.size());
                preset_ = presets_[size_t((presetIndex() + (code == UiCode::Right ? 1 : n - 1)) % n)].name;
                brakeReverses_ = presets_[size_t(presetIndex())].brakeReverses;
                if (preset_ != kCustomPreset || controls_.choice().hasCustom) load(preset_, bindings_);
                sounds.play("SELECT");
                show(w);
            } else if (focus_ == -1) {
                brakeReverses_ = !brakeReverses_;
                sounds.play("SELECT");
                show(w);
            } else if (onRow && !keyboardMine()) {
                sounds.play("NO");  // a pad's player: no keys of theirs to bind
            } else if (onRow) {
                column_ = column_ == Column::Keyboard ? Column::Pad : Column::Keyboard;
                sounds.play("SELECT");
                show(w);
            }
            break;
        case UiCode::Select:
            sounds.play("CLICK");
            if (onRow) {
                startCapture();
            } else if (focus_ == -1) {
                brakeReverses_ = !brakeReverses_;
            } else if (focus_ == int(rows_.size())) {
                bindings_ = defaults_;  // the game's own
                preset_ = presets_[0].name;
                brakeReverses_ = presets_[0].brakeReverses;
            } else if (focus_ == int(rows_.size()) + 1) {
                // DONE: the preset kept; CUSTOM's bindings written.
                save();
                return Result::Done;
            }
            show(w);
            break;
        case UiCode::Back:
            sounds.play("CLICK");
            return Result::Back;
        default:
            break;
    }
    return Result::None;
}

} // namespace play
