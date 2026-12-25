#include "input/touch_driving.h"

#include "core/config_file.h"
#include "core/game_files.h"
#include "core/log.h"

#include <algorithm>
#include <cmath>

namespace input {

namespace {

constexpr float kPi = 3.14159265f;

TouchKey::Anchor anchorNamed(const toml::node& node, const std::string& source) {
    const std::string name = core::configText(node);
    if (name == "left") return TouchKey::Anchor::Left;
    if (name == "right") return TouchKey::Anchor::Right;
    if (name == "centre") return TouchKey::Anchor::Centre;
    core::configError(node, source, "anchor is left, right or centre, not " + name);
}

float number(const toml::table& t, const char* key, float otherwise) {
    if (const toml::node* n = t.get(key)) {
        if (auto v = n->value<double>()) return float(*v);
    }
    return otherwise;
}

TouchKey readKey(const toml::table& t, const std::string& source) {
    TouchKey k;
    if (const toml::node* n = t.get("name")) k.name = core::configText(*n);
    k.label = t.get("label") ? core::configText(*t.get("label")) : k.name;
    if (const toml::node* n = t.get("icon")) k.icon = core::configText(*n);
    if (const toml::node* n = t.get("kind")) {
        const std::string kind = core::configText(*n);
        if (kind == "pad") {
            k.kind = TouchKey::Kind::Pad;
        } else if (kind != "button") {
            core::configError(*n, source, "kind is button or pad, not " + kind);
        }
    }
    if (const toml::node* n = t.get("anchor")) k.anchor = anchorNamed(*n, source);
    k.x = number(t, "x", 0), k.y = number(t, "y", 0), k.w = number(t, "w", 80), k.h = number(t, "h", 80);
    k.round = t["round"].value_or(false);
    k.once = t["once"].value_or(false);
    k.manualGears = t["manual-gears"].value_or(false);
    k.freeRoam = t["free-roam"].value_or(false);
    k.accent = t["accent"].value_or(false);
    if (const toml::node* n = t.get("steering")) k.steering = core::configText(*n);
    if (const toml::table* actions = t["actions"].as_table()) {
        for (const auto& [action, value] : *actions) {
            const auto v = value.value<double>();
            if (!v) core::configError(value, source, "an action's value is a number");
            k.actions[std::string(action.str())] = float(*v);
        }
    }
    return k;
}

bool inside(const TouchDriving::Shown& s, float px, float py, float aspect) {
    if (px < s.x || px > s.x + s.w || py < s.y || py > s.y + s.h) return false;
    if (!s.key->round) return true;
    // An ellipse in the window's fractions: a circle on the screen.
    const float dx = (px - (s.x + s.w * 0.5f)) * aspect / (s.w * aspect * 0.5f);
    const float dy = (py - (s.y + s.h * 0.5f)) / (s.h * 0.5f);
    return dx * dx + dy * dy <= 1.0f;
}

} // namespace

const TouchLayout* TouchSettings::layoutFor(const std::string& raceType) const {
    for (const TouchLayout& l : layouts) {
        if (std::find(l.raceTypes.begin(), l.raceTypes.end(), raceType) != l.raceTypes.end()) return &l;
    }
    return layouts.empty() ? nullptr : &layouts.front();
}

TouchSettings parseTouchSettings(const std::string& text, const std::string& source) {
    const toml::table config = core::parseConfig(text, source);
    TouchSettings s;
    if (const toml::table* tilt = config["tilt"].as_table()) {
        s.tiltMaxDegrees = number(*tilt, "max-degrees", s.tiltMaxDegrees);
        s.tiltDeadDegrees = number(*tilt, "dead-degrees", s.tiltDeadDegrees);
        s.tiltSmoothSeconds = number(*tilt, "smooth-seconds", s.tiltSmoothSeconds);
    }
    if (const toml::array* layouts = config["layouts"].as_array()) {
        for (const toml::node& n : *layouts) {
            const toml::table* t = n.as_table();
            if (!t) continue;
            TouchLayout l;
            if (const toml::node* name = t->get("name")) l.name = core::configText(*name);
            if (const toml::node* types = t->get("race-types")) l.raceTypes = core::configList(*types);
            l.padRange = number(*t, "pad-range", l.padRange);
            if (const toml::array* keys = (*t)["keys"].as_array()) {
                for (const toml::node& k : *keys) {
                    if (const toml::table* kt = k.as_table()) l.keys.push_back(readKey(*kt, source));
                }
            }
            s.layouts.push_back(std::move(l));
        }
    }
    return s;
}

TouchSettings loadTouchSettings() {
    auto data = core::GameFiles::readConfig("touch.toml");
    if (!data) {
        core::logWarning("touch.toml not found: no touch keys in races");
        return {};
    }
    try {
        return parseTouchSettings({data->begin(), data->end()}, "touch.toml");
    } catch (const std::exception& e) {
        core::logWarning(e.what());
        return {};
    }
}

std::optional<TouchSteering> touchSteeringNamed(const std::string& name) {
    if (name == "tilt") return TouchSteering::Tilt;
    if (name == "pad") return TouchSteering::Pad;
    if (name == "buttons") return TouchSteering::Buttons;
    return std::nullopt;
}

const char* touchSteeringName(TouchSteering steering) {
    switch (steering) {
        case TouchSteering::Pad:
            return "pad";
        case TouchSteering::Buttons:
            return "buttons";
        default:
            return "tilt";
    }
}

bool TouchDriving::visible(const TouchKey& key, const Options& options) {
    if (key.manualGears && !options.manualGears) return false;
    if (key.freeRoam && !options.freeRoam) return false;
    if (!key.steering.empty() && key.steering != touchSteeringName(options.steering)) return false;
    return true;
}

void TouchDriving::place(const TouchKey& key, float aspect, const float safeInsets[4], float& x, float& y, float& w,
                         float& h) {
    // Height units to the window's fractions: y by the height, x by the width.
    const float toX = 1.0f / (kLayoutHeight * aspect), toY = 1.0f / kLayoutHeight;
    w = key.w * toX, h = key.h * toY;
    switch (key.anchor) {
        case TouchKey::Anchor::Left:
            x = safeInsets[0] + key.x * toX;
            break;
        case TouchKey::Anchor::Right:
            x = 1.0f - safeInsets[2] - key.x * toX - w;
            break;
        case TouchKey::Anchor::Centre:
            x = 0.5f + key.x * toX - w * 0.5f;
            break;
    }
    y = key.y * toY;
    y = std::max(y, safeInsets[1]);
    y = std::min(y, 1.0f - safeInsets[3] - h);
}

void TouchDriving::update(const platform::Devices& devices, const TouchLayout& layout, const TouchSettings& settings,
                          const Options& asked, double seconds) {
    Options options = asked;
    // No accelerometer: the slide pad instead.
    if (options.steering == TouchSteering::Tilt && !devices.tilt) options.steering = TouchSteering::Pad;

    shown_.clear();
    for (const TouchKey& k : layout.keys) {
        if (!visible(k, options)) continue;
        Shown s;
        s.key = &k;
        place(k, options.aspect, devices.safeInsets, s.x, s.y, s.w, s.h);
        shown_.push_back(s);
    }

    // The steering pad's finger: taken where it lands, kept until let go.
    std::vector<uint64_t> landed;
    for (const platform::PointerEvent& ev : devices.pointerEvents) {
        if (ev.kind == platform::PointerEvent::Kind::Up) {
            if (padFinger_ && *padFinger_ == ev.at.id) padFinger_.reset();
            continue;
        }
        if (ev.kind != platform::PointerEvent::Kind::Down) continue;
        landed.push_back(ev.at.id);
        if (padFinger_) continue;
        for (const Shown& s : shown_) {
            if (s.key->kind == TouchKey::Kind::Pad && inside(s, ev.at.x, ev.at.y, options.aspect)) {
                padFinger_ = ev.at.id;
                padOrigin_[0] = padNow_[0] = ev.at.x;
                padOrigin_[1] = padNow_[1] = ev.at.y;
                break;
            }
        }
    }
    // The pad gone (another steering chosen), or its finger no longer down.
    const bool padShown =
        std::any_of(shown_.begin(), shown_.end(), [](const Shown& s) { return s.key->kind == TouchKey::Kind::Pad; });
    const auto down = [&](uint64_t id) {
        return std::any_of(devices.pointers.begin(), devices.pointers.end(),
                           [&](const platform::Pointer& p) { return p.id == id; });
    };
    if (padFinger_ && (!padShown || !down(*padFinger_))) padFinger_.reset();

    actions_.clear();
    const auto give = [&](const std::string& action, float v) {
        float& a = actions_[action];
        if (std::fabs(v) > std::fabs(a)) a = v;
    };
    float padSteering = 0.0f;
    for (const platform::Pointer& p : devices.pointers) {
        if (padFinger_ && p.id == *padFinger_) {
            padNow_[0] = p.x, padNow_[1] = p.y;
            const float slide = (p.x - padOrigin_[0]) * options.aspect * kLayoutHeight;
            padSteering = std::clamp(slide / std::max(1.0f, layout.padRange), -1.0f, 1.0f);
            continue;
        }
        const bool justLanded = std::find(landed.begin(), landed.end(), p.id) != landed.end();
        for (Shown& s : shown_) {
            if (s.key->kind != TouchKey::Kind::Button || !inside(s, p.x, p.y, options.aspect)) continue;
            s.pressed = true;
            if (s.key->once && !justLanded) continue;
            for (const auto& [action, v] : s.key->actions) give(action, v);
        }
    }
    // A finger down and up again between two frames: a tap on a `once` key.
    for (const platform::PointerEvent& ev : devices.pointerEvents) {
        if (ev.kind != platform::PointerEvent::Kind::Down || down(ev.at.id)) continue;
        for (Shown& s : shown_) {
            if (s.key->kind == TouchKey::Kind::Button && s.key->once && inside(s, ev.at.x, ev.at.y, options.aspect)) {
                for (const auto& [action, v] : s.key->actions) give(action, v);
            }
        }
    }

    // The tilt: the phone turned like a wheel (about the screen's normal),
    // its right side down steering right, smoothed over the time constant.
    float tiltSteering = 0.0f;
    if (options.steering == TouchSteering::Tilt && devices.tilt) {
        const float degrees = std::atan2(-devices.up[0], devices.up[1]) * 180.0f / kPi;
        const float beyond = std::max(0.0f, std::fabs(degrees) - settings.tiltDeadDegrees);
        const float range = std::max(1.0f, settings.tiltMaxDegrees - settings.tiltDeadDegrees);
        const float target = std::copysign(std::min(1.0f, beyond / range), degrees);
        if (!tiltStarted_) tilt_ = target, tiltStarted_ = true;
        const float k =
            settings.tiltSmoothSeconds > 0.0f ? 1.0f - std::exp(-float(seconds) / settings.tiltSmoothSeconds) : 1.0f;
        tilt_ += (target - tilt_) * k;
        tiltSteering = tilt_;
    } else {
        tiltStarted_ = false;
    }
    steering_ = padFinger_ ? padSteering : tiltSteering;
    if (const auto it = actions_.find("STEERING"); it != actions_.end() && std::fabs(it->second) > std::fabs(steering_))
        steering_ = it->second;
    if (steering_ != 0.0f) actions_["STEERING"] = steering_;
}

void TouchDriving::release() {
    actions_.clear();
    padFinger_.reset();
    for (Shown& s : shown_) s.pressed = false;
    tiltStarted_ = false;
    steering_ = 0.0f;
}

} // namespace input
