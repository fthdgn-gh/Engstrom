#include "play/motion_blur.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace play {

namespace {

// A vertex in clip space from screen fractions (0..1, y down), white with
// `alpha`, sampling at (u, v).
gfx::Vertex screenVertex(float x, float y, uint8_t alpha, float u, float v) {
    gfx::Vertex out{};
    out.position[0] = x * 2.0f - 1.0f;
    out.position[1] = 1.0f - y * 2.0f;
    out.normal[2] = 1;
    out.colour[0] = out.colour[1] = out.colour[2] = 255;
    out.colour[3] = alpha;
    out.uv[0] = u;
    out.uv[1] = v;
    return out;
}

// The game's truncation of an alpha to a byte.
uint8_t alphaByte(float a) {
    return uint8_t(std::clamp(int(a), 0, 255));
}

gfx::DrawCall overlay(gfx::MeshId mesh, uint32_t indices, gfx::TextureId texture, gfx::BlendMode blend) {
    gfx::DrawCall call;
    call.mesh = mesh;
    call.indexCount = indices;
    call.texture = texture;
    call.sampler.addressU = call.sampler.addressV = gfx::AddressMode::Clamp;
    call.blend = blend;
    call.shading = gfx::Shading::Prelit;
    call.overlay = true;
    call.wholeFrame = true;  // over all of the 3D, not only the layout area
    call.fog = false;
    call.doubleSided = true;
    call.vertexAlpha = true;  // the fan's alpha, not the kept frame's (the game's SELECTARG2 DIFFUSE)
    return call;
}

} // namespace

MotionBlur::MotionBlur(gfx::Device& device, uint32_t width, uint32_t height)
    : device_(device), width_(width), height_(height) {
    for (gfx::TextureId& t : targets_) t = device_.createRenderTexture(width_, height_);
    const std::vector<gfx::Vertex> quad = {screenVertex(0, 0, 255, 0, 0), screenVertex(1, 0, 255, 1, 0),
                                           screenVertex(0, 1, 255, 0, 1), screenVertex(1, 1, 255, 1, 1)};
    quad_ = device_.createMesh(quad, {0, 1, 2, 2, 1, 3});
}

MotionBlur::~MotionBlur() {
    if (fan_) device_.destroyMesh(fan_);
    if (cutFan_) device_.destroyMesh(cutFan_);
    if (quad_) device_.destroyMesh(quad_);
    for (gfx::TextureId t : targets_) {
        if (t) device_.destroyTexture(t);
    }
}

gfx::TextureId MotionBlur::begin(float edge, float centre, float seconds, bool always) {
    edge_ = edge;
    centre_ = centre;
    // The game blends once a frame at its 60 a second: per frame here, the
    // same per 1/60 s (the previous image's share and its zoom raised to
    // the frame's share of a game frame).
    gameFrames_ = std::clamp(seconds * 60.0f, 0.0f, 4.0f);
    blurring_ = edge != 0.0f || centre != 0.0f;
    active_ = (blurring_ || always) && targets_[0] && targets_[1];
    // A frame not kept: picking up again later starts afresh, not from a
    // stale image.
    if (!active_) havePrevious_ = false;
    return active_ ? targets_[current_] : 0;
}

void MotionBlur::blend() {
    if (!active_ || !blurring_ || !havePrevious_) return;
    // The alphas: the centre's amount, the corners' 1.5 x the
    // edge amount within 0.05..0.99, the edge midpoints' their mean x 128.
    const float k = gameFrames_;
    const float corner = std::pow(std::clamp(1.5f * edge_, 0.05f, 0.99f), k);
    const float centre = std::pow(centre_, k);
    const uint8_t centreA = alphaByte(centre * 255.0f), cornerA = alphaByte(corner * 255.0f);
    const uint8_t midA = alphaByte((corner + centre) * 128.0f);
    // The previous image sampled 0.985 of the way out (a game frame's
    // zoom): magnified about the centre.
    const float zoom = std::pow(0.985f, k);
    const auto at = [&](float x, float y, uint8_t a) {
        return screenVertex(x, y, a, (x - 0.5f) * zoom + 0.5f, (y - 0.5f) * zoom + 0.5f);
    };
    const std::vector<gfx::Vertex> fan = {at(0.5f, 0.5f, centreA), at(0, 0, cornerA), at(0.5f, 0, midA),
                                          at(1, 0, cornerA),       at(1, 0.5f, midA), at(1, 1, cornerA),
                                          at(0.5f, 1, midA),       at(0, 1, cornerA), at(0, 0.5f, midA)};
    std::vector<uint16_t> indices;
    for (uint16_t i = 1; i <= 8; ++i) indices.insert(indices.end(), {0, i, uint16_t(i % 8 + 1)});
    if (fan_) device_.destroyMesh(fan_);
    fan_ = device_.createMesh(fan, indices);
    device_.draw(overlay(fan_, uint32_t(indices.size()), targets_[1 - current_], gfx::BlendMode::AlphaBlend));
}

void MotionBlur::present(float gain, float cut) {
    if (!active_) return;
    gfx::DrawCall call = overlay(quad_, 6, targets_[current_], gfx::BlendMode::Opaque);
    for (int i = 0; i < 3; ++i) call.tint[i] = gain;
    device_.draw(call);
    if (cut > 0.0f && havePrevious_) {
        // The cut transition: the previous image (as rendered, not times
        // the exposure) over it, by an alpha that runs from the centre and
        // corners, 1 - the progress, to the edge midpoints, about 0.71 x it
        // (the game's sum, its 0.2929 not scaled to 255).
        const uint8_t outer = alphaByte((1.0f - cut) * 255.0f);
        const uint8_t mid = alphaByte(cut * 0.7071f * 255.0f + cut * 0.2929f);
        const auto at = [](float x, float y, uint8_t a) { return screenVertex(x, y, a, x, y); };
        const std::vector<gfx::Vertex> fan = {at(0.5f, 0.5f, outer), at(0, 0, outer),  at(0.5f, 0, mid),
                                              at(1, 0, outer),       at(1, 0.5f, mid), at(1, 1, outer),
                                              at(0.5f, 1, mid),      at(0, 1, outer),  at(0, 0.5f, mid)};
        std::vector<uint16_t> indices;
        for (uint16_t i = 1; i <= 8; ++i) indices.insert(indices.end(), {0, i, uint16_t(i % 8 + 1)});
        if (cutFan_) device_.destroyMesh(cutFan_);
        cutFan_ = device_.createMesh(fan, indices);
        device_.draw(overlay(cutFan_, uint32_t(indices.size()), targets_[1 - current_], gfx::BlendMode::AlphaBlend));
    }
    // The targets swap at the end of the frame: this image is the next frame's previous.
    current_ = 1 - current_;
    havePrevious_ = true;
}

} // namespace play
