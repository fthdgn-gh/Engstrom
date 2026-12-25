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

// A key without a picture: a box and its label.
constexpr float kFill[4] = {0.05f, 0.05f, 0.07f, 0.38f};
constexpr float kPressed[4] = {0.85f, 0.85f, 0.9f, 0.45f};
constexpr float kLabel[4] = {1.0f, 1.0f, 1.0f, 0.85f};
constexpr float kThumb[4] = {1.0f, 1.0f, 1.0f, 0.35f};
// The plates' pixels a layout unit at most (a 540-tall screen's pixel).
constexpr float kMaxScale = 2.0f;

// A layer's texture with its smaller levels (each half the last, down to 4
// pixels on its shorter side), the colours weighed by their cover.
gfx::TextureId layerTexture(gfx::Device& device, const TouchLayer& layer) {
    std::vector<std::vector<uint8_t>> pixels{layer.rgba};
    std::vector<std::pair<int, int>> sizes{{layer.width, layer.height}};
    while (std::min(sizes.back().first, sizes.back().second) >= 8) {
        const auto [w, h] = sizes.back();
        const int nw = w / 2, nh = h / 2;
        const std::vector<uint8_t>& from = pixels.back();
        std::vector<uint8_t> to(size_t(nw) * size_t(nh) * 4);
        for (int y = 0; y < nh; ++y) {
            for (int x = 0; x < nw; ++x) {
                float sum[4] = {0, 0, 0, 0};
                for (int dy = 0; dy < 2; ++dy) {
                    for (int dx = 0; dx < 2; ++dx) {
                        const uint8_t* p = &from[(size_t(y * 2 + dy) * size_t(w) + size_t(x * 2 + dx)) * 4];
                        const float a = p[3] / 255.0f;
                        for (int c = 0; c < 3; ++c) sum[c] += p[c] * a;
                        sum[3] += a;
                    }
                }
                uint8_t* q = &to[(size_t(y) * size_t(nw) + size_t(x)) * 4];
                for (int c = 0; c < 3; ++c) q[c] = sum[3] > 0.0f ? uint8_t(std::lround(sum[c] / sum[3])) : 0;
                q[3] = uint8_t(std::lround(sum[3] / 4.0f * 255.0f));
            }
        }
        pixels.push_back(std::move(to));
        sizes.emplace_back(nw, nh);
    }
    std::vector<gfx::TextureLevel> levels;
    for (size_t i = 0; i < pixels.size(); ++i)
        levels.push_back({uint32_t(sizes[i].first), uint32_t(sizes[i].second), pixels[i].data(), pixels[i].size()});
    return device.createTexture(gfx::TextureFormat::RGBA8, levels);
}

// A key's plate: its box, or a centred square of it (a disc's).
struct Plate {
    float x, y, w, h;
};

Plate plateOf(const input::TouchDriving::Shown& s, float width, float height) {
    const input::TouchKey& k = *s.key;
    if (k.kind != input::TouchKey::Kind::Pad && !k.round) return {s.x, s.y, s.w, s.h};
    const float side = std::min(s.w * width, s.h * height) * touchPlateShare(k);
    const float w = side / width, h = side / height;
    return {s.x + (s.w - w) * 0.5f, s.y + (s.h - h) * 0.5f, w, h};
}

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
    options_.freeRoam = options.freeRoam;
    style_ = options.style;
    showKeys_ = options.keys;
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
}

TouchKeys::~TouchKeys() {
    device_.destroyMesh(square_);
    device_.destroyMesh(disc_);
    for (const auto& [name, look] : looks_) {
        for (gfx::TextureId t : look.textures) device_.destroyTexture(t);
    }
}

void TouchKeys::trackDevice(const platform::Devices& d) {
    const bool was = inUse_;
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
    if (inUse_ != was) core::logDiagnostic(inUse_ ? "touch: in use" : "touch: a key or pad in use");
}

void TouchKeys::update(const platform::Devices& devices, double seconds, bool driving, input::Actions& actions) {
    trackDevice(devices);
    const bool show = showKeys_ && layout_ && inUse_ && driving;
    if (!show) {
        if (shown_) driving_.release();
        shown_ = false;
        held_.clear();
        return;
    }
    shown_ = true;
    options_.aspect = aspect_;
    driving_.update(devices, *layout_, settings_, options_, seconds);
    actions.feed(driving_.actions());
    for (const input::TouchDriving::Shown& s : driving_.shown()) {
        if (s.pressed) {
            held_[s.key->name] += float(seconds);
        } else {
            held_.erase(s.key->name);
        }
    }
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

void TouchKeys::makeLooks(float height) {
    looksMade_ = true;
    if (!layout_ || !showKeys_) return;
    // Every key of the layout (which show can change: tilt steers by the
    // pad without an accelerometer), its plate at the screen's pixels (at
    // most kMaxScale a layout unit).
    const float scale = std::clamp(height / 540.0f, 1.0f, kMaxScale);
    for (const input::TouchKey& k : layout_->keys) {
        if (k.icon.empty() || !touchIconShape(k.icon)) continue;
        const bool square = k.kind == input::TouchKey::Kind::Pad || k.round;
        const float w = square ? std::min(k.w, k.h) * touchPlateShare(k) : k.w;
        const float h = square ? w : k.h;
        Look& look = looks_[k.name];
        look.look = touchLook(style_, k, int(std::lround(w * scale)), int(std::lround(h * scale)));
        for (const TouchLayer& layer : look.look.layers) look.textures.push_back(layerTexture(device_, layer));
    }
    core::logInfo(std::string("touch: the keys drawn (") + touchStyleName(style_) + ")");
}

void TouchKeys::draw(scene::UiScreen& text, float width, float height, const TouchColours& colours, float nitro) {
    if (height > 0.0f) aspect_ = width / height;
    if (!looksMade_ && height > 0.0f) makeLooks(height);
    if (!shown_) return;
    // A key's layers over its plate (smaller pressed, in some looks); a
    // key with none: a box and its label.
    struct Label {
        std::string text;
        float x, y;
        float rgba[4];
        float slant = 0.0f;
    };
    std::vector<Label> labels;
    for (const input::TouchDriving::Shown& s : driving_.shown()) {
        const input::TouchKey& k = *s.key;
        const bool pressed = s.pressed || (k.kind == input::TouchKey::Kind::Pad && driving_.padHeld());
        const auto found = looks_.find(k.name);
        if (found == looks_.end()) {
            fill(s.x, s.y, s.w, s.h, k.round, pressed ? kPressed : kFill);
            Label l{k.label, s.x + s.w * 0.5f, s.y + s.h * 0.5f, {}};
            std::copy(kLabel, kLabel + 4, l.rgba);
            labels.push_back(l);
            continue;
        }
        const TouchLook& look = found->second.look;
        Plate p = plateOf(s, width, height);
        if (pressed && look.pressedScale != 1.0f) {
            const float w = p.w * look.pressedScale, h = p.h * look.pressedScale;
            p = {p.x + (p.w - w) * 0.5f, p.y + (p.h - h) * 0.5f, w, h};
        }
        for (size_t i = 0; i < look.layers.size(); ++i) {
            const TouchLayer& layer = look.layers[i];
            if ((layer.when == TouchLayer::When::Down && !pressed) || (layer.when == TouchLayer::When::Up && pressed))
                continue;
            float rgba[4];
            const auto held = held_.find(k.name);
            touchTint(style_, layer, k, pressed, colours, nitro, rgba, held == held_.end() ? 0.0f : held->second);
            if (rgba[3] <= 0.0f) continue;
            const float x0 = p.x + p.w * layer.rect[0], y0 = p.y + p.h * layer.rect[1];
            fill(x0, y0, p.x + p.w * layer.rect[2] - x0, p.y + p.h * layer.rect[3] - y0, false, rgba,
                 found->second.textures[i]);
        }
        if (look.label) {
            Label l{k.label, p.x + p.w * look.labelX, p.y + p.h * look.labelY, {}, look.labelSlant};
            for (char& c : l.text) {
                if (c == '|') c = ' ';
            }
            TouchLayer text;
            text.tint = TouchLayer::Tint::Text;
            touchTint(style_, text, k, pressed, colours, nitro, l.rgba);
            labels.push_back(l);
        }
    }
    // The pad's thumb: where the finger landed, and where it is now.
    if (driving_.padHeld()) {
        const float r = 0.09f, rx = r / aspect_;
        fill(driving_.padOriginX() - rx * 0.5f, driving_.padOriginY() - r * 0.5f, rx, r, true, kFill);
        fill(driving_.padNowX() - rx * 0.5f, driving_.padNowY() - r * 0.5f, rx, r, true, kThumb);
    }
    if (labels.empty()) return;
    // The labels, centred; a "|" breaks the line.
    text.setWholeFrame(true);
    const float step = text.textStep(width, height, kFont, 14.0f);
    for (const Label& label : labels) {
        std::vector<std::string> lines;
        size_t from = 0;
        for (size_t bar; (bar = label.text.find('|', from)) != std::string::npos; from = bar + 1)
            lines.push_back(label.text.substr(from, bar - from));
        lines.push_back(label.text.substr(from));
        const float cy = label.y * height;
        float baseline = cy + step * 0.35f - step * 0.5f * float(lines.size() - 1);
        text.setTextSlant(label.slant);
        for (const std::string& line : lines) {
            // Leaning about its baseline: its middle moved back over the line.
            const float cx = label.x * width - label.slant * (baseline - cy);
            const float w = text.textWidth(width, height, kFont, line);
            text.drawText(device_, width, height, kFont, std::trunc(cx - w * 0.5f), std::trunc(baseline), line,
                          label.rgba);
            baseline += step;
        }
    }
    text.setTextSlant(0.0f);
    text.setWholeFrame(false);
}

} // namespace play
