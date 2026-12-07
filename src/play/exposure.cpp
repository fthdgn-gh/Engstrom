#include "play/exposure.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "core/log.h"

namespace play {

namespace {

constexpr uint32_t kWidth = 128, kHeight = 64;  // the measurement's size
constexpr float kFrom = 0.2f, kTo = 0.8f;       // the part of the image measured (u and v)
constexpr float kTarget = 0.8f;                 // where the exposed bright end settles
constexpr float kBrightShare = 0.7f, kMeanShare = 0.3f;
constexpr float kDamping = 0.5f;  // the step's share of the last one
constexpr float kMaxStep = 0.02f;
constexpr float kMinGain = 0.8f, kMaxGain = 2.0f;
constexpr float kTail = 0.02f;  // the histogram's share above the "98th percentile"
constexpr float kGameFrame = 1.0f / 60.0f;

gfx::Vertex corner(float x, float y, float u, float v) {
    gfx::Vertex out{};
    out.position[0] = x * 2.0f - 1.0f;
    out.position[1] = 1.0f - y * 2.0f;
    out.normal[2] = 1;
    out.colour[0] = out.colour[1] = out.colour[2] = out.colour[3] = 255;
    out.uv[0] = u;
    out.uv[1] = v;
    return out;
}

} // namespace

Exposure::Exposure(gfx::Device& device, int late) : device_(device) {
    targets_.resize(size_t(std::max(0, late)) + 1);
    for (gfx::TextureId& t : targets_) t = device_.createRenderTexture(kWidth, kHeight);
    const std::vector<gfx::Vertex> quad = {corner(0, 0, kFrom, kFrom), corner(1, 0, kTo, kFrom),
                                           corner(0, 1, kFrom, kTo), corner(1, 1, kTo, kTo)};
    quad_ = device_.createMesh(quad, {0, 1, 2, 2, 1, 3});
}

Exposure::~Exposure() {
    if (quad_) device_.destroyMesh(quad_);
    for (gfx::TextureId t : targets_) {
        if (t) device_.destroyTexture(t);
    }
}

void Exposure::step(float l98, float mean, float& gain, float& velocity) {
    const float err = kTarget - (kBrightShare * l98 + kMeanShare * mean) * gain;
    velocity = std::clamp((1.0f - kDamping) * err + kDamping * velocity, -kMaxStep, kMaxStep);
    gain += velocity;
    if (gain < kMinGain) {
        gain = kMinGain;
        velocity = std::max(velocity, 0.0f);
    }
    if (gain > kMaxGain) {
        gain = kMaxGain;
        velocity = std::min(velocity, 0.0f);
    }
}

void Exposure::measure(gfx::TextureId scene, float seconds) {
    pending_ += seconds;
    const gfx::TextureId target = targets_[next_];
    if (!scene || !target || pending_ < kGameFrame) return;
    // The middle of the image at 128 x 64.
    gfx::FrameParams frame;
    frame.target.texture = target;
    frame.clearColour[0] = frame.clearColour[1] = frame.clearColour[2] = 0.0f;
    if (!device_.beginFrame(frame)) return;
    gfx::DrawCall call;
    call.mesh = quad_;
    call.indexCount = 6;
    call.texture = scene;
    call.sampler.addressU = call.sampler.addressV = gfx::AddressMode::Clamp;
    call.blend = gfx::BlendMode::Opaque;
    call.shading = gfx::Shading::Unlit;
    call.overlay = true;
    call.wholeFrame = true;  // over all of the 3D, not only the layout area
    call.fog = false;
    call.doubleSided = true;
    device_.draw(call);
    device_.endFrame();
    // The oldest measurement (this one when not late), once there is one.
    next_ = (next_ + 1) % targets_.size();
    drawn_ = std::min(drawn_ + 1, targets_.size());
    if (drawn_ < targets_.size()) return;
    const gfx::Image image = device_.readTexture(targets_[next_]);
    if (image.rgba.empty()) return;
    // Its luminance histogram: the 98th percentile and the mean.
    std::array<double, 256> histogram{};
    const size_t pixels = image.rgba.size() / 4;
    for (size_t i = 0; i < pixels; ++i) {
        const uint8_t* p = &image.rgba[i * 4];
        const double l = 0.30 * p[0] + 0.59 * p[1] + 0.11 * p[2];
        histogram[size_t(std::clamp(int(l), 0, 255))] += 1.0;
    }
    double mean = 0.0;
    for (size_t i = 0; i < 256; ++i) {
        histogram[i] /= double(pixels);
        mean += double(i) * histogram[i];
    }
    double tail = 0.0;
    size_t l98 = 255;
    for (size_t i = 256; i-- > 0;) {
        tail += histogram[i];
        if (tail >= kTail) {
            l98 = i;
            break;
        }
    }
    if (core::diagnosticsOn() && ++logged_ % 120 == 1) {
        char line[96];
        std::snprintf(line, sizeof line, "exposure: bright end %u, mean %.0f, gain %.2f", unsigned(l98), mean, gain_);
        core::logDiagnostic(line);
    }
    // The game moves E once a frame at its 60 a second.
    while (pending_ >= kGameFrame) {
        pending_ -= kGameFrame;
        step(float(l98) / 255.0f, float(mean / 255.0), gain_, velocity_);
    }
}

} // namespace play
