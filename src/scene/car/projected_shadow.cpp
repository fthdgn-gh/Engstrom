#include "scene/car/projected_shadow.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace scene {

namespace {

constexpr uint32_t kSize = 256;        // the silhouette texture, square
constexpr float kPullBack = 5.0f;      // cm behind the sphere the camera stands
constexpr float kReach = 300.0f;       // cm past the sphere's far side the ground is taken
constexpr float kLift = 9.0f;          // cm the ground is lifted
constexpr float kMinNormalY = 0.5f;    // ground only: steeper triangles are walls
constexpr float kStrength = 0.25f;     // the darkest it gets
constexpr float kWidescreen = 1.333f;  // the camera's width factor with widescreen on
constexpr float kRangeSq = 1e8f;       // cm^2 (100 m) to the camera, along the ground
constexpr size_t kMaxTriangles = 333;  // taken from the ground
constexpr size_t kMaxVertices = 998;   // after clipping

struct Point {
    core::Vec3 p;
    float u, v;
};

// Keeps the part of the polygon where a u + b v > c.
std::vector<Point> clip(const std::vector<Point>& in, float a, float b, float c) {
    std::vector<Point> out;
    for (size_t i = 0; i < in.size(); ++i) {
        const Point& p = in[i];
        const Point& q = in[(i + 1) % in.size()];
        const float dp = a * p.u + b * p.v - c, dq = a * q.u + b * q.v - c;
        if (dp > 0) out.push_back(p);
        if ((dp > 0) != (dq > 0)) {
            const float t = dp / (dp - dq);
            out.push_back({p.p + (q.p - p.p) * t, p.u + (q.u - p.u) * t, p.v + (q.v - p.v) * t});
        }
    }
    return out;
}

} // namespace

ProjectedShadow::ProjectedShadow(gfx::Device& device) : device_(device) {
    target_ = device_.createRenderTexture(kSize, kSize);
}

ProjectedShadow::~ProjectedShadow() {
    if (mesh_) device_.destroyMesh(mesh_);
    if (target_) device_.destroyTexture(target_);
}

void ProjectedShadow::centre(const CarModel& car, core::Vec3& c, float& r) {
    // The sphere round the model's box. Its centre's offset from the car is
    // taken once, as the car first stands, and then kept in world axes: the
    // game's does not turn with the car.
    const core::Vec3 lo = car.modelBoundsMin(), hi = car.modelBoundsMax();
    const core::Mat4& m = car.placement();
    const core::Vec3 position{m.m[3], m.m[7], m.m[11]};
    if (!haveOffset_) {
        offset_ = m.transformPoint((lo + hi) * 0.5f) - position;
        haveOffset_ = true;
    }
    c = position + offset_;
    const core::Vec3 half = (hi - lo) * 0.5f;
    r = std::sqrt(core::dot(half, half));
}

bool ProjectedShadow::inRange(const CarModel& car, const core::Vec3& eye) {
    core::Vec3 c;
    float r = 0;
    centre(car, c, r);
    const float dx = c.x - eye.x, dz = c.z - eye.z;
    return dx * dx + dz * dz - r * r <= kRangeSq;
}

void ProjectedShadow::update(const CarModel& car, const core::Vec3& light, float strength, bool widescreen,
                             const GroundDecal::GroundQuery& ground) {
    indexCount_ = 0;  // (its stream mesh is refilled below)
    if (!target_ || strength <= 0.0f) return;

    core::Vec3 c;
    float r = 0;
    centre(car, c, r);
    if (r <= 0.0f) return;
    // The camera's axes: across U, up R, along the light D.
    const core::Vec3 d = light;
    const core::Vec3 right = core::normalize(core::cross(d, core::Vec3{1, 0, 0}));
    const core::Vec3 up = core::cross(right, d);
    const core::Vec3 eye = c - d * (r + kPullBack);

    // The silhouette: white casters on black.
    gfx::FrameParams frame;
    frame.view = {{up.x, up.y, up.z, -core::dot(up, eye), right.x, right.y, right.z, -core::dot(right, eye), d.x, d.y,
                   d.z, -core::dot(d, eye), 0, 0, 0, 1}};
    frame.cameraPosition = eye;
    frame.orthoHalfWidth = widescreen ? r * kWidescreen : r;
    frame.orthoHalfHeight = r;
    frame.zNear = 0.01f;
    frame.zFar = 3.0f * r + 10.0f;
    frame.clearColour[0] = frame.clearColour[1] = frame.clearColour[2] = frame.clearColour[3] = 0.0f;
    frame.target.texture = target_;
    if (!device_.beginFrame(frame)) return;
    car.drawSilhouette(device_);
    device_.endFrame();

    // The ground around it: in x and z, the box over the sphere's square
    // across the light from r before the centre to r + 300 cm past it.
    float minX = 1e30f, maxX = -1e30f, minZ = 1e30f, maxZ = -1e30f;
    for (float a : {-r, r}) {
        for (float b : {-r, r}) {
            for (float t : {-r, r + kReach}) {
                const core::Vec3 p = c + up * a + right * b + d * t;
                minX = std::min(minX, p.x), maxX = std::max(maxX, p.x);
                minZ = std::min(minZ, p.z), maxZ = std::max(maxZ, p.z);
            }
        }
    }
    scratch_.clear();
    if (ground) ground(minX, minZ, maxX, maxZ, scratch_);

    // Each point's place in the texture is its projection along the light.
    const uint8_t alpha = uint8_t(std::lround(std::clamp(kStrength * strength, 0.0f, 1.0f) * 255.0f));
    std::vector<gfx::Vertex> vertices;
    std::vector<uint16_t> indices;
    size_t taken = 0;
    for (const GroundDecal::Triangle& tri : scratch_) {
        if (taken >= kMaxTriangles || vertices.size() >= kMaxVertices) break;
        if (tri.normalY <= kMinNormalY) continue;
        ++taken;
        std::vector<Point> poly;
        for (const core::Vec3& corner : tri.corners) {
            const core::Vec3 p{corner.x, corner.y + kLift, corner.z};
            const core::Vec3 q = p - c;
            poly.push_back({p, 0.5f + core::dot(q, up) / (2.0f * r), 0.5f - core::dot(q, right) / (2.0f * r)});
        }
        poly = clip(poly, 1, 0, 0);
        poly = clip(poly, -1, 0, -1);
        poly = clip(poly, 0, 1, 0);
        poly = clip(poly, 0, -1, -1);
        if (poly.size() < 3 || vertices.size() + poly.size() > kMaxVertices) continue;
        const uint16_t first = uint16_t(vertices.size());
        for (const Point& q : poly) {
            gfx::Vertex v{};
            v.position[0] = q.p.x, v.position[1] = q.p.y, v.position[2] = q.p.z;
            v.normal[1] = 1;
            v.colour[3] = alpha;
            v.uv[0] = q.u, v.uv[1] = q.v;
            vertices.push_back(v);
        }
        for (size_t k = 1; k + 1 < poly.size(); ++k) {
            indices.insert(indices.end(), {first, uint16_t(first + k), uint16_t(first + k + 1)});
        }
    }
    if (indices.empty()) return;
    if (!mesh_) mesh_ = device_.createStreamMesh();
    device_.updateStreamMesh(mesh_, vertices, indices);
    indexCount_ = uint32_t(indices.size());
}

void ProjectedShadow::draw(gfx::Device& device) const {
    if (!mesh_ || !indexCount_) return;
    gfx::DrawCall call;
    call.mesh = mesh_;
    call.indexCount = indexCount_;
    call.texture = target_;
    call.sampler.addressU = call.sampler.addressV = gfx::AddressMode::Clamp;
    call.sampler.mipFilter = gfx::Filter::Nearest;
    call.blend = gfx::BlendMode::AlphaBlend;
    call.shading = gfx::Shading::BlurredShadow;
    call.doubleSided = true;
    call.fog = false;
    device.draw(call);
}

} // namespace scene
