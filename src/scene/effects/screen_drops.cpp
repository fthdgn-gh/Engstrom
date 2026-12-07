#include "scene/effects/screen_drops.h"

#include "scene/effects/effect_material.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace scene {

namespace {

constexpr float kMaxStep = 0.05f;   // the update's step cap
constexpr float kCut = 1000.0f;     // cm a frame: a camera cut, nothing moves
constexpr float kMargin = 0.1f;     // off screen by 10% of it: respawn
constexpr float kStampSq = 100.0f;  // a new trail point every 10 px
// The camera's motion is measured per frame in the game, so its look
// depends on the frame rate; the port measures it per 1/60 s (a choice).
constexpr float kFrameRate = 60.0f;

gfx::Vertex screenVertex(float x, float y, float width, float height, uint8_t alpha, float u, float v) {
    // TexShape2D (program 0x10002): render-target pixels straight to clip
    // space, y down.
    gfx::Vertex out{};
    out.position[0] = x / width * 2.0f - 1.0f;
    out.position[1] = 1.0f - y / height * 2.0f;
    out.normal[2] = 1;
    out.colour[0] = out.colour[1] = out.colour[2] = 255;
    out.colour[3] = alpha;
    out.uv[0] = u, out.uv[1] = v;
    return out;
}

// The alpha byte as the game stores it: the low byte of the truncated
// value, so a negative one wraps (dead drops no longer respawned).
uint8_t alphaByte(float a) {
    return uint8_t(int32_t(a));
}

} // namespace

ScreenDrops::ScreenDrops(const assets::EffectDef& def, EffectContext& context)
    : ParticleEffect(def), device_(context.device) {
    // MATERIAL_NAME is not read: the game's texture is fixed.
    texture_ = context.materials.texture("rainsmear", sampler_);
    sampler_.addressU = sampler_.addressV = gfx::AddressMode::Clamp;
    // At the start every drop is at (0, 0), size 0, with a random life.
    drops_.resize(size_t(std::max(def.points, 0)));
    for (Drop& d : drops_) d.life = random01();
}

ScreenDrops::~ScreenDrops() {
    if (mesh_) device_.destroyMesh(mesh_);
}

float ScreenDrops::random01() {
    return float(random_() - random_.min()) / float(random_.max() - random_.min());
}

void ScreenDrops::update(const EffectFrame& frame) {
    float dt = std::min(frame.seconds, kMaxStep);
    if (dt <= 0.0f) return;
    const core::Vec3 delta = (frame.eye - previous_) * (1.0f / kFrameRate / dt);
    previous_ = frame.eye;
    const float speed = std::sqrt(core::dot(delta, delta)) + 0.1f;  // S, cm a frame
    const float a = core::dot(frame.right, delta), b = core::dot(frame.up, delta);
    const float c = core::dot(frame.forward, delta);
    const float accelRight = (lastRight_ - a) / dt, accelUp = (lastUp_ - b) / dt;
    lastRight_ = a, lastUp_ = b;
    if (speed > kCut) return;

    // Pushed out from the focus only while the camera moves forwards.
    const float forward = c / (std::sqrt(a * a + b * b + c * c) + 1.1920929e-7f);
    const float radial = forward > 0.1f ? def_.emitSpeed : 0.0f;
    const float w = frame.width, h = frame.height;
    const float cx = w * 0.5f, cy = h * 0.75f;
    const float mx = kMargin * w, my = kMargin * h;
    const float amount = intensity_;
    const int active = int(float(def_.points) * amount);
    const float sizeScale = (amount + 1.0f) * 0.5f;

    for (size_t i = 0; i < drops_.size(); ++i) {
        Drop& d = drops_[i];
        // Back at a random place when dead or off the screen. (The game
        // tests the bottom against the right edge: kept.)
        if (int(i) < active && (d.life >= 1.0f || d.x < -mx || d.y < -my || d.x > w + mx || d.y > w + my)) {
            d.life = 0.0f;
            d.size = (random01() * def_.growthRate + def_.startSize) * sizeScale;
            d.tail = 0, d.head = 1, d.count = 1;
            d.x = random01() * w;
            d.y = random01() * h;
            d.lastX = d.x, d.lastY = d.y;
            d.trail[0] = {d.x, d.y, d.x, d.y};
        }

        // Slide: out from the focus, down, against the camera's
        // acceleration, with a wobble that grows with speed; big drops move
        // faster.
        const float dx = d.x - cx, dy = d.y - cy;
        const float r = std::sqrt(dx * dx + dy * dy);
        const float push = (r + 10.0f) * speed * speed * radial;
        const float sinT = r > 0.0f ? dx / r : 0.0f, cosT = r > 0.0f ? dy / r : 1.0f;
        const float wobble = speed * def_.randomDrift + 4.0f;
        const float vy = push * cosT + def_.gravity - 0.1f * accelUp + wobble * std::sin((0.003f * speed + 0.1f) * d.y);
        const float vx = push * sinT - 0.1f * accelRight + wobble * std::cos((0.004f * speed + 0.1f) * d.x);
        d.x += vx * d.size * dt;
        d.y += vy * d.size * dt;

        // Fade from 40% as it ages; it ages faster at speed.
        d.alpha = alphaByte((1.0f - d.life) * 0.4f * 255.0f);
        d.life += (10.0f + speed) * (0.2f * amount + 0.8f) * 0.01f * dt;

        // A new trail point, size wide, every 10 px.
        const float tx = d.lastX - d.x, ty = d.lastY - d.y;
        if (tx * tx + ty * ty > kStampSq) {
            const float k = 0.5f * d.size / std::sqrt(tx * tx + ty * ty);
            const float ox = k * tx, oy = k * ty;
            d.trail[size_t(d.head)] = {d.x - oy, d.y + ox, d.x + oy, d.y - ox};
            d.head = (d.head + 1) % 6;
            d.lastX = d.x, d.lastY = d.y;
            if (d.head == d.tail) d.tail = (d.tail + 1) % 6;
            if (d.count < 6) ++d.count;
        }
        d.trail[size_t(d.head)] = {d.x, d.y, d.x, d.y};  // the tip
    }
}

void ScreenDrops::draw(gfx::Device& device, const EffectFrame& frame) {
    if (frame.width <= 0.0f || frame.height <= 0.0f) return;
    update(frame);
    if (!texture_) return;

    // The trails (one strip each, alpha rising from 0 at the oldest point;
    // drawn only with 3 points or more), then every drop's quad, in order.
    std::vector<gfx::Vertex> v;
    std::vector<uint16_t> indices;
    const float w = frame.width, h = frame.height;
    for (const Drop& d : drops_) {
        if (d.count <= 2) continue;
        const float step = float(d.alpha) / 255.0f / float(d.count);
        float t = 0.0f;
        const uint16_t first = uint16_t(v.size());
        for (int k = 0, idx = d.tail; k < d.count; ++k, idx = (idx + 1) % 6) {
            const auto& e = d.trail[size_t(idx)];
            const uint8_t alpha = alphaByte(t * 255.0f);
            t += step;
            v.push_back(screenVertex(e[0], e[1], w, h, alpha, 0.5f, 0.5f));
            v.push_back(screenVertex(e[2], e[3], w, h, alpha, 0.6f, 0.6f));
        }
        for (int k = 0; k + 1 < d.count; ++k) {
            const uint16_t q = uint16_t(first + 2 * k);
            for (uint16_t n : {q, uint16_t(q + 1), uint16_t(q + 2), uint16_t(q + 1), uint16_t(q + 3), uint16_t(q + 2)})
                indices.push_back(n);
        }
    }
    for (const Drop& d : drops_) {
        const float s = d.size;
        const uint16_t q = uint16_t(v.size());
        v.push_back(screenVertex(d.x - s, d.y - s, w, h, d.alpha, 0, 0));
        v.push_back(screenVertex(d.x - s, d.y + s, w, h, d.alpha, 0, 1));
        v.push_back(screenVertex(d.x + s, d.y - s, w, h, d.alpha, 1, 0));
        v.push_back(screenVertex(d.x + s, d.y + s, w, h, d.alpha, 1, 1));
        for (uint16_t n : {q, uint16_t(q + 1), uint16_t(q + 2), uint16_t(q + 2), uint16_t(q + 1), uint16_t(q + 3)})
            indices.push_back(n);
    }
    if (indices.empty()) return;
    if (!mesh_) mesh_ = device_.createStreamMesh();
    device_.updateStreamMesh(mesh_, v, indices);

    // Texture x vertex colour, source alpha / inverse, no depth, no culling.
    gfx::DrawCall call;
    call.mesh = mesh_;
    call.indexCount = uint32_t(indices.size());
    call.texture = texture_;
    call.sampler = sampler_;
    call.blend = gfx::BlendMode::AlphaBlend;
    call.shading = gfx::Shading::Prelit;
    call.overlay = true;
    call.wholeFrame = true;  // over all of the 3D, not only the layout area
    call.fog = false;
    call.doubleSided = true;
    device.draw(call);
}

} // namespace scene
