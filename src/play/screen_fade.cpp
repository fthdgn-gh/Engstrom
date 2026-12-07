#include "play/screen_fade.h"

#include <algorithm>
#include <vector>

namespace play {

namespace {

gfx::Vertex corner(float x, float y) {
    gfx::Vertex out{};
    out.position[0] = x * 2.0f - 1.0f;
    out.position[1] = 1.0f - y * 2.0f;
    out.normal[2] = 1;
    out.colour[0] = out.colour[1] = out.colour[2] = out.colour[3] = 255;
    out.uv[0] = x;
    out.uv[1] = y;
    return out;
}

} // namespace

ScreenFade::ScreenFade(gfx::Device& device) : device_(device) {
    const std::vector<gfx::Vertex> quad = {corner(0, 0), corner(1, 0), corner(0, 1), corner(1, 1)};
    quad_ = device_.createMesh(quad, {0, 1, 2, 2, 1, 3});
}

ScreenFade::~ScreenFade() {
    if (quad_) device_.destroyMesh(quad_);
}

void ScreenFade::draw(float alpha) const {
    if (alpha <= 0.0f || !quad_) return;
    gfx::DrawCall call;
    call.mesh = quad_;
    call.indexCount = 6;
    call.blend = gfx::BlendMode::AlphaBlend;
    call.shading = gfx::Shading::Unlit;
    call.overlay = true;
    call.wholeFrame = true;  // over all of the 3D, not only the layout area
    call.fog = false;
    call.doubleSided = true;
    call.tint[0] = call.tint[1] = call.tint[2] = 0.0f;
    call.tint[3] = std::min(alpha, 1.0f);
    device_.draw(call);
}

} // namespace play
