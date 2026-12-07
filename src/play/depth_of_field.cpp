#include "play/depth_of_field.h"

#include <cmath>
#include <cstdint>
#include <vector>

namespace play {

namespace {

// The small image the previous frame shrinks into.
constexpr uint32_t kSmallWidth = 512, kSmallHeight = 256;
// Each sampling of an image is 1/256 of it up and to the left.
constexpr float kShift = 1.0f / 256.0f;
// The game's near plane (its least, which the race camera's is taken to
// be): the steps' planes are placed by it.
constexpr float kGameNear = 15.0f;

// A white vertex with `alpha` at (x, y, z), sampling at (u, v).
gfx::Vertex vertex(core::Vec3 p, uint8_t alpha, float u, float v) {
    gfx::Vertex out{};
    out.position[0] = p.x;
    out.position[1] = p.y;
    out.position[2] = p.z;
    out.normal[2] = 1;
    out.colour[0] = out.colour[1] = out.colour[2] = 255;
    out.colour[3] = alpha;
    out.uv[0] = u;
    out.uv[1] = v;
    return out;
}

} // namespace

void DepthOfField::steps(float focus, Step out[4]) {
    // Each plane is the focus's depth on the game's depth scale moved by k
    // over its w: where a pixel's depth matches it, d = Df n / (n - k).
    struct Plane {
        float k;
        uint8_t alpha;  // (the x87 path's; the SSE path's are 64, 31, 31, 102)
    };
    static const Plane planes[4] = {{10.0f, 63}, {4.5f, 30}, {-12.0f, 30}, {-20.0f, 102}};
    for (int i = 0; i < 4; ++i) {
        const float d = focus * kGameNear / (kGameNear - planes[i].k);
        // A plane in front of the game's near plane is clamped onto it there,
        // where nothing is nearer.
        out[i] = {d < kGameNear ? 0.0f : d, planes[i].alpha, planes[i].k < 0.0f};
    }
}

DepthOfField::DepthOfField(gfx::Device& device) : device_(device) {
    small_ = device_.createRenderTexture(kSmallWidth, kSmallHeight);
    // Clip space, y up; the image's v runs down.
    const auto corner = [](float x, float y) {
        return vertex({x * 2.0f - 1.0f, 1.0f - y * 2.0f, 0.0f}, 255, x - kShift, y - kShift);
    };
    shrink_ = device_.createMesh({corner(0, 0), corner(1, 0), corner(0, 1), corner(1, 1)}, {0, 1, 2, 2, 1, 3});
    planes_ = device_.createStreamMesh();
}

DepthOfField::~DepthOfField() {
    if (planes_) device_.destroyMesh(planes_);
    if (shrink_) device_.destroyMesh(shrink_);
    if (small_) device_.destroyTexture(small_);
}

bool DepthOfField::prepare(gfx::TextureId previous) {
    if (!previous || !small_) return false;
    gfx::FrameParams frame;
    frame.target.texture = small_;
    if (!device_.beginFrame(frame)) return false;
    gfx::DrawCall call;
    call.mesh = shrink_;
    call.indexCount = 6;
    call.texture = previous;
    call.sampler.addressU = call.sampler.addressV = gfx::AddressMode::Clamp;
    call.blend = gfx::BlendMode::Opaque;
    call.shading = gfx::Shading::Unlit;
    call.overlay = true;
    call.wholeFrame = true;  // over all of the 3D, not only the layout area
    call.fog = false;
    call.doubleSided = true;
    device_.draw(call);
    device_.endFrame();
    return true;
}

void DepthOfField::blend(const View& view) {
    const float focus = view.matrix.transformPoint(view.focus).z;
    if (focus <= 0.0f) return;  // (the game has no guard: behind the eye, nothing sensible)
    Step s[4];
    steps(focus, s);
    // Each plane a screen-filling quad at its depth, a little past the
    // frame's edges (its image sampled to match), in world space.
    const core::Mat4 toWorld = core::affineInverse(view.matrix);
    const float tanX = std::tan(view.fovX * 0.5f) * 1.02f, tanY = std::tan(view.fovY * 0.5f) * 1.02f;
    const float uvLow = 0.5f - 0.5f * 1.02f - kShift, uvHigh = 0.5f + 0.5f * 1.02f - kShift;
    std::vector<gfx::Vertex> vertices;
    std::vector<uint16_t> indices;
    for (const Step& step : s) {
        // (A plane beyond the far plane would be clipped: just inside it,
        // where only the sky is.)
        const float d = std::fmin(step.depth, view.zFar * 0.999f);
        if (step.depth <= view.zNear) continue;
        const auto at = [&](float sx, float sy, float u, float v) {
            return vertex(toWorld.transformPoint({sx * tanX * d, sy * tanY * d, d}), step.alpha, u, v);
        };
        const uint16_t first = uint16_t(vertices.size());
        vertices.push_back(at(-1, 1, uvLow, uvLow));
        vertices.push_back(at(1, 1, uvHigh, uvLow));
        vertices.push_back(at(-1, -1, uvLow, uvHigh));
        vertices.push_back(at(1, -1, uvHigh, uvHigh));
        indices.insert(indices.end(), {first, uint16_t(first + 1), uint16_t(first + 2), uint16_t(first + 2),
                                       uint16_t(first + 1), uint16_t(first + 3)});
    }
    if (indices.empty()) return;
    device_.updateStreamMesh(planes_, vertices, indices);
    // In the game's order (the planes behind, then those in front), each
    // over what passed before.
    uint32_t firstIndex = 0;
    for (const Step& step : s) {
        if (step.depth <= view.zNear) continue;
        gfx::DrawCall call;
        call.mesh = planes_;
        call.firstIndex = firstIndex;
        call.indexCount = 6;
        call.texture = small_;
        call.sampler.addressU = call.sampler.addressV = gfx::AddressMode::Clamp;
        call.blend = gfx::BlendMode::AlphaBlend;  // (the scene's alpha kept)
        call.shading = gfx::Shading::Prelit;
        call.vertexAlpha = true;
        call.fog = false;
        call.doubleSided = true;
        call.depthGreater = step.nearer;
        device_.draw(call);
        firstIndex += 6;
    }
}

} // namespace play
