#include "play/touch_keys.h"

#include "core/log.h"
#include "input/actions.h"
#include "play/touch_icons.h"
#include "scene/ui/ui_screen.h"

#include <algorithm>
#include <cmath>

namespace play {

namespace {

constexpr const char* kFont = "goodtime11";
constexpr int kDiscSegments = 32;

// The keys' look: dark glass, lighter while pressed; GAS in the accent.
constexpr float kFill[4] = {0.05f, 0.05f, 0.07f, 0.38f};
constexpr float kPressed[4] = {0.85f, 0.85f, 0.9f, 0.45f};
constexpr float kAccent[4] = {0.95f, 0.45f, 0.08f, 0.42f};
constexpr float kAccentPressed[4] = {1.0f, 0.6f, 0.2f, 0.7f};
constexpr float kLabel[4] = {1.0f, 1.0f, 1.0f, 0.85f};
constexpr float kThumb[4] = {1.0f, 1.0f, 1.0f, 0.35f};
// The pictures: white, see-through until pressed; GAS in the accent.
constexpr float kIcon[4] = {1.0f, 1.0f, 1.0f, 0.62f};
constexpr float kIconPressed[4] = {1.0f, 1.0f, 1.0f, 0.95f};
constexpr float kIconAccent[4] = {1.0f, 0.55f, 0.15f, 0.8f};
constexpr float kIconAccentPressed[4] = {1.0f, 0.72f, 0.35f, 1.0f};
constexpr int kIconSize = 256;  // the largest level's pixels (then halves)

gfx::Vertex corner(float x, float y) {
    gfx::Vertex v{};
    v.position[0] = x;
    v.position[1] = y;
    v.normal[2] = 1;
    v.colour[0] = v.colour[1] = v.colour[2] = v.colour[3] = 255;
    v.uv[0] = x;
    v.uv[1] = y;
    return v;
}

} // namespace

TouchKeys::TouchKeys(gfx::Device& device, const std::string& raceType, const Options& options)
    : device_(device), settings_(input::loadTouchSettings()) {
    layout_ = settings_.layoutFor(raceType);
    options_.steering = options.steering;
    options_.manualGears = options.manualGears;
    if (layout_) core::logInfo("touch: the " + layout_->name + " keys (" + raceType + ")");
    // A unit square and a unit disc (0..1), placed by the draw's model.
    square_ = device_.createMesh({corner(0, 0), corner(1, 0), corner(0, 1), corner(1, 1)}, {0, 1, 2, 2, 1, 3});
    std::vector<gfx::Vertex> disc{corner(0.5f, 0.5f)};
    std::vector<uint16_t> fan;
    for (int i = 0; i <= kDiscSegments; ++i) {
        const float a = float(i) / kDiscSegments * 6.2831853f;
        disc.push_back(corner(0.5f + 0.5f * std::cos(a), 0.5f + 0.5f * std::sin(a)));
        if (i > 0) fan.insert(fan.end(), {0, uint16_t(i), uint16_t(i + 1)});
    }
    disc_ = device_.createMesh(disc, fan);
    // The layout's pictures, each drawn once at its levels' sizes.
    if (layout_) {
        for (const input::TouchKey& k : layout_->keys) {
            if (k.icon.empty() || icons_.count(k.icon)) continue;
            std::vector<std::vector<uint8_t>> pixels;
            std::vector<gfx::TextureLevel> levels;
            for (int size = kIconSize; size >= 16; size /= 2) pixels.push_back(touchIcon(k.icon, size));
            if (pixels.front().empty()) {
                core::logWarning("touch.toml: no picture \"" + k.icon + "\" (" + k.name + ")");
                icons_[k.icon] = 0;
                continue;
            }
            int size = kIconSize;
            for (const auto& level : pixels) {
                levels.push_back({uint32_t(size), uint32_t(size), level.data(), level.size()});
                size /= 2;
            }
            icons_[k.icon] = device_.createTexture(gfx::TextureFormat::RGBA8, levels);
        }
    }
}

TouchKeys::~TouchKeys() {
    device_.destroyMesh(square_);
    device_.destroyMesh(disc_);
    for (const auto& [name, texture] : icons_) {
        if (texture) device_.destroyTexture(texture);
    }
}

void TouchKeys::trackDevice(const platform::Devices& d) {
    // The start: touch when the screen takes fingers and no pad is there.
    if (first_) {
        first_ = false;
        inUse_ = d.touchscreen && d.gamepads.empty();
    }
    // A finger landing (not the mouse): touch.
    for (const platform::PointerEvent& ev : d.pointerEvents) {
        if (ev.kind == platform::PointerEvent::Kind::Down && ev.at.id != platform::Pointer::kMouse) inUse_ = true;
    }
    // A key newly down, a pad's button newly down or a stick or trigger
    // newly past half way: not touch.
    bool other = false;
    keys_.resize(d.keys.size());
    for (size_t k = 0; k < d.keys.size(); ++k) {
        other = other || (d.keys[k] && !keys_[k]);
        keys_[k] = d.keys[k];
    }
    constexpr size_t nb = size_t(platform::GamepadButton::Count), na = size_t(platform::GamepadAxis::Count);
    buttons_.resize(d.gamepads.size() * nb);
    axes_.resize(d.gamepads.size() * na);
    for (size_t p = 0; p < d.gamepads.size(); ++p) {
        for (size_t b = 0; b < nb; ++b) {
            other = other || (d.gamepads[p].buttons[b] && !buttons_[p * nb + b]);
            buttons_[p * nb + b] = d.gamepads[p].buttons[b];
        }
        for (size_t a = 0; a < na; ++a) {
            const bool past = std::fabs(d.gamepads[p].axes[a]) > 0.5f;
            other = other || (past && !axes_[p * na + a]);
            axes_[p * na + a] = past;
        }
    }
    if (other) inUse_ = false;
}

void TouchKeys::update(const platform::Devices& devices, double seconds, bool driving, input::Actions& actions) {
    trackDevice(devices);
    const bool show = layout_ && inUse_ && driving;
    if (!show) {
        if (shown_) driving_.release();
        shown_ = false;
        return;
    }
    shown_ = true;
    options_.aspect = aspect_;
    driving_.update(devices, *layout_, settings_, options_, seconds);
    actions.feed(driving_.actions());
}

void TouchKeys::fill(float x, float y, float w, float h, bool round, const float rgba[4], gfx::TextureId texture) {
    // Window fractions (y down) to -1..1 (y up) over the whole frame.
    gfx::DrawCall call;
    call.mesh = round ? disc_ : square_;
    call.indexCount = round ? kDiscSegments * 3 : 6;
    call.texture = texture;
    call.sampler = {gfx::Filter::Linear, gfx::Filter::Linear, gfx::Filter::Linear, gfx::AddressMode::Clamp,
                    gfx::AddressMode::Clamp};
    call.shading = gfx::Shading::Unlit;
    call.blend = gfx::BlendMode::AlphaBlend;
    call.overlay = true;
    call.wholeFrame = true;
    call.fog = false;
    call.doubleSided = true;
    std::copy(rgba, rgba + 4, call.tint);
    call.model = core::Mat4::identity();
    call.model.m[0] = w * 2.0f;
    call.model.m[3] = x * 2.0f - 1.0f;
    call.model.m[5] = -h * 2.0f;
    call.model.m[7] = 1.0f - y * 2.0f;
    device_.draw(call);
}

void TouchKeys::draw(scene::UiScreen& text, float width, float height) {
    if (height > 0.0f) aspect_ = width / height;
    if (!shown_) return;
    // A key's picture, square, as big as fits in its box (a little bigger
    // pressed); a key with none: a box and its label.
    std::vector<const input::TouchDriving::Shown*> labelled;
    for (const input::TouchDriving::Shown& s : driving_.shown()) {
        const input::TouchKey& k = *s.key;
        const bool pressed = s.pressed || (k.kind == input::TouchKey::Kind::Pad && driving_.padHeld());
        const auto icon = icons_.find(k.icon);
        if (icon == icons_.end() || !icon->second) {
            const float* colour = k.accent ? (pressed ? kAccentPressed : kAccent) : (pressed ? kPressed : kFill);
            fill(s.x, s.y, s.w, s.h, k.round, colour);
            labelled.push_back(&s);
            continue;
        }
        // The pad's wheel: half its box.
        const float share = k.kind == input::TouchKey::Kind::Pad ? 0.5f : pressed ? 1.0f : 0.92f;
        const float side = std::min(s.w * width, s.h * height) * share;
        const float w = side / width, h = side / height;
        const float* colour =
            k.accent ? (pressed ? kIconAccentPressed : kIconAccent) : (pressed ? kIconPressed : kIcon);
        fill(s.x + (s.w - w) * 0.5f, s.y + (s.h - h) * 0.5f, w, h, false, colour, icon->second);
    }
    // The pad's thumb: where the finger landed, and where it is now.
    if (driving_.padHeld()) {
        const float r = 0.09f, rx = r / aspect_;
        fill(driving_.padOriginX() - rx * 0.5f, driving_.padOriginY() - r * 0.5f, rx, r, true, kFill);
        fill(driving_.padNowX() - rx * 0.5f, driving_.padNowY() - r * 0.5f, rx, r, true, kThumb);
    }
    if (labelled.empty()) return;
    // The labels, centred; a "|" breaks the line.
    text.setWholeFrame(true);
    const float step = text.textStep(width, height, kFont, 14.0f);
    for (const input::TouchDriving::Shown* s : labelled) {
        std::vector<std::string> lines;
        size_t from = 0;
        for (size_t bar; (bar = s->key->label.find('|', from)) != std::string::npos; from = bar + 1)
            lines.push_back(s->key->label.substr(from, bar - from));
        lines.push_back(s->key->label.substr(from));
        const float cx = (s->x + s->w * 0.5f) * width, cy = (s->y + s->h * 0.5f) * height;
        float baseline = cy + step * 0.35f - step * 0.5f * float(lines.size() - 1);
        for (const std::string& line : lines) {
            const float w = text.textWidth(width, height, kFont, line);
            text.drawText(device_, width, height, kFont, std::trunc(cx - w * 0.5f), std::trunc(baseline), line, kLabel);
            baseline += step;
        }
    }
    text.setWholeFrame(false);
}

} // namespace play
