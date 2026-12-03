#include "game/camera/track_intro.h"

#include "physics/collision_mesh.h"

#include <algorithm>
#include <cmath>

namespace game {

namespace {

constexpr float kCutSeconds = 1.0f;  // the transition at a cut

// Uniform Catmull-Rom through p1..p2.
core::Vec3 catmullRom(core::Vec3 p0, core::Vec3 p1, core::Vec3 p2, core::Vec3 p3, float t) {
    const float t2 = t * t, t3 = t2 * t;
    return (p1 * 2.0f + (p2 - p0) * t + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * t2 +
            (p1 * 3.0f - p0 - p2 * 3.0f + p3) * t3) *
           0.5f;
}

// The game's slerp: the shorter way round, a plain lerp for
// tiny angles, not normalised. Quaternions w, x, y, z.
void slerp(const float a[4], const float b[4], float t, float out[4]) {
    float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
    float sign = 1.0f;
    if (d < 0.0f) {
        d = -d;
        sign = -1.0f;
    }
    const float theta = std::acos(std::min(d, 1.0f));
    float wa = 1.0f - t, wb = t;
    if (std::fabs(theta) >= 1e-6f) {
        const float s = std::sin(theta);
        wa = std::sin((1.0f - t) * theta) / s;
        wb = std::sin(t * theta) / s;
    }
    for (int i = 0; i < 4; ++i) out[i] = a[i] * wa + b[i] * wb * sign;
}

core::Vec3 vec(const float v[3]) {
    return {v[0], v[1], v[2]};
}

// The view from `eye` along a game heading (0 looks along +z, positive
// towards -x) and pitch (> 0 looks up).
core::Mat4 viewFrom(core::Vec3 eye, float heading, float pitch) {
    const core::Vec3 forward{-std::sin(heading) * std::cos(pitch), std::sin(pitch),
                             std::cos(heading) * std::cos(pitch)};
    return core::Mat4::lookAt(eye, eye + forward * 100.0f, {0, 1, 0});
}

} // namespace

TrackIntro::TrackIntro(assets::IntroCamera camera) : camera_(std::move(camera)) {
    done_ = camera_.shots.empty();
    if (!done_) show(camera_.shots[0].keys[0]);
}

void TrackIntro::show(const assets::IntroKey& key) {
    position_ = vec(key.position);
    std::copy(key.rotation, key.rotation + 4, rotation_);
    fov_ = key.fov;
}

bool TrackIntro::update(float seconds) {
    if (done_) return false;
    // The transition after a cut runs on its own clock.
    if (cutTimer_ > 0.0f) {
        cutTimer_ -= seconds;
        transition_ = cutTimer_ > 0.0f ? 1.0f - cutTimer_ / kCutSeconds : -1.0f;
    }
    const assets::IntroShot& shot = camera_.shots[shot_];
    // Hold on the first key for the shot's delay.
    if (clock_ < shot.delay) {
        clock_ += seconds;
        show(shot.keys[0]);
        return true;
    }
    const size_t n = shot.keys.size();
    size_t i = size_t(u_);
    if (i < n) u_ += seconds / std::max(shot.keys[i].time, 1e-6f);
    i = size_t(u_);
    if (i >= n) {
        // The shot is over: cut to the next one (the camera keeps this
        // frame), or end.
        u_ = 0;
        clock_ = 0;
        if (++shot_ >= camera_.shots.size()) {
            done_ = true;
            transition_ = -1.0f;
            return false;
        }
        cutTimer_ = kCutSeconds;
        transition_ = 0.0f;
        return true;
    }
    const float t = u_ - float(i);
    const auto& k = shot.keys;
    if (i + 1 < n) {
        // Position on a Catmull-Rom through the keys, the first and last
        // doubled; rotation and FOV straight between the two.
        const auto point = [&](size_t p) { return vec(k[std::min(p == 0 ? 0 : p - 1, n - 1)].position); };
        position_ = catmullRom(point(i), point(i + 1), point(i + 2), point(i + 3), t);
        slerp(k[i].rotation, k[i + 1].rotation, t, rotation_);
        fov_ = k[i].fov + (k[i + 1].fov - k[i].fov) * t;
    } else {
        show(k[i]);
    }
    return true;
}

core::Mat4 TrackIntro::viewMatrix() const {
    // The camera's frame from the quaternion: column 1 is up,
    // column 2 the view direction.
    const float w = rotation_[0], x = rotation_[1], y = rotation_[2], z = rotation_[3];
    const core::Vec3 up{2 * (x * y - w * z), 1 - 2 * (x * x + z * z), 2 * (y * z + w * x)};
    const core::Vec3 forward{2 * (x * z + w * y), 2 * (y * z - w * x), 1 - 2 * (x * x + y * y)};
    return core::Mat4::lookAt(position_, position_ + forward * 100.0f, up);
}

PreStartCamera::PreStartCamera(const std::vector<assets::GridPoint>& grid, const physics::CollisionMesh* ground) {
    if (grid.empty()) return;
    // The grid's middle, half width and half length across the pole's
    // heading (forward (sin h, 0, cos h)).
    const float h = grid[0].heading, c = std::cos(h), s = std::sin(h);
    core::Vec3 mean;
    for (const auto& g : grid) mean = mean + vec(g.position) * (1.0f / float(grid.size()));
    float halfWidth = 0, halfLength = 0;
    for (const auto& g : grid) {
        const core::Vec3 d = vec(g.position) - mean;
        halfWidth = std::max(halfWidth, std::fabs(-c * d.x + s * d.z));
        halfLength = std::max(halfLength, std::fabs(s * d.x + c * d.z));
    }
    const core::Vec3 ahead = core::Vec3{s, 0, c} * (halfLength + 400.0f);
    const core::Vec3 side = core::Vec3{-c, 0, s} * halfWidth;
    const auto onGround = [&](core::Vec3 p) {
        float y = p.y;
        if (ground) ground->groundHeight(p.x, p.z, 1e6f, y, 2e6f);  // the topmost surface, as the game queries it
        return core::Vec3{p.x, y + 65.0f, p.z};
    };
    from_ = onGround(mean + ahead + side);
    to_ = onGround(mean + ahead - side);
    position_ = from_;
}

void PreStartCamera::update(float seconds, core::Vec3 target) {
    position_ = from_ + (to_ - from_) * std::min(s_, 1.0f);
    s_ += 0.3f * seconds;  // across in 3.33 s
    // Look at the target, higher the farther it is.
    const core::Vec3 d = target - position_;
    const float r = std::sqrt(d.x * d.x + d.z * d.z);
    const float lift = r > 0.0f ? std::clamp(1.0f - 2000.0f / r, 0.0f, 1.0f) * 120.0f : 0.0f;
    pitch_ = std::atan2(d.y + lift, r);
    heading_ = -std::atan2(d.x, d.z);
}

core::Mat4 PreStartCamera::viewMatrix() const {
    return viewFrom(position_, heading_, pitch_);
}

} // namespace game
