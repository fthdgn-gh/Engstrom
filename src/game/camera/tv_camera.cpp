#include "game/camera/tv_camera.h"

#include "game/race/route_line.h"
#include "physics/collision_mesh.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace game {

namespace {

constexpr float kPi = 3.14159265f;
// The director's shots: 11 ten times, 12 four, 5 and 13 twice.
constexpr int kShots[18] = {12, 11, 11, 11, 11, 11, 11, 5, 5, 13, 13, 12, 12, 12, 11, 11, 11, 11};
// A car's size for the cameras' "too close" tests (GUESS
// the model's bounding radius).
constexpr float kCarRadius = 250.0f;

float wrapPi(float a) {
    while (a > kPi) a -= 2.0f * kPi;
    while (a < -kPi) a += 2.0f * kPi;
    return a;
}

float length(core::Vec3 v) {
    return std::sqrt(core::dot(v, v));
}

core::Vec3 carPoint(const TvCamera::Inputs& in) {
    return {in.car.m[3], in.car.m[7], in.car.m[11]};
}

// Looking at a target, as the game does: higher the farther the target is.
void lookAngles(core::Vec3 eye, core::Vec3 target, float& pitch, float& heading) {
    const core::Vec3 d = target - eye;
    const float r = std::sqrt(d.x * d.x + d.z * d.z);
    const float raise = r > 0.0f ? std::clamp(1.0f - 2000.0f / r, 0.0f, 1.0f) * 120.0f : 0.0f;
    pitch = std::atan2(d.y + raise, r);
    heading = -std::atan2(d.x, d.z);
}

} // namespace

void TvCamera::start() {
    // The near chase view for 5 s first (docs/formats/cameras.md, "TV shots (after the finish)").
    active_ = true;
    mode_ = 0;
    shotTime_ = 0;
    shotLength_ = 5.0f;
    firstShot_ = true;
    progress_ = 1.0f;
    picking_ = false;
}

void TvCamera::update(const Inputs& in, float seconds) {
    if (!active_) return;
    const float dt = std::max(seconds, 0.0f);
    // The director's tick: the random reseeded every frame.
    ++counter_;
    random_.seed = counter_ + uint32_t(std::lround(shotTime_ * 10000.0f));
    random_.next();
    shotTime_ += holdTick_ ? 0.0f : dt;
    holdTick_ = false;
    black_ = false;
    updateLook(in, dt);
    // The cut transition runs over 0.5 s. A shot that runs out starts it
    // on its last frame; the next shot is picked on the tick after.
    if (progress_ < 1.0f) progress_ = std::min(progress_ + 2.0f * dt, 1.0f);
    if (shotTime_ > shotLength_) {
        if (!picking_) {
            picking_ = true;
            progress_ = 0.0f;
        } else {
            picking_ = false;
            pick(in);
        }
    }

    if (place_) {
        place_ = false;
        placeTrackside(in);
    }
    switch (mode_) {
        case 11:
            trackside(in, dt);
            break;
        case 12:
            tracking(in, dt);
            break;
        case 13:
            road(in, dt);
            break;
        case 5:
            bumper(in);
            break;
        case 8:
            snapLook(lookPoint(in));
            break;
        default:
            break;
    }
}

void TvCamera::updateLook(const Inputs& in, float dt) {
    // The car's point averaged with its slipstream partners'. A change of
    // the pair, or a jump of over 1 m, eases from what was shown to the new
    // middle over (1 - cos pi t) / 2, t falling 0.5 a second.
    core::Vec3 sum = carPoint(in);
    for (const core::Vec3& p : in.partners) sum = sum + p;
    const core::Vec3 offset = sum * (1.0f / float(in.partners.size() + 1)) - carPoint(in);
    if (in.partners.size() != lookCount_ || length(offset - lookTo_) > 100.0f) {
        lookFrom_ = lookShown_;
        lookEase_ = 1.0f;
        lookCount_ = in.partners.size();
    }
    lookTo_ = offset;
    lookEase_ = std::max(0.0f, lookEase_ - 0.5f * dt);
    const float w = (1.0f - std::cos(3.14159265f * lookEase_)) * 0.5f;
    lookShown_ = lookTo_ + (lookFrom_ - lookTo_) * w;
}

core::Vec3 TvCamera::lookPoint(const Inputs& in) const {
    return carPoint(in) + lookShown_;
}

void TvCamera::pick(const Inputs& in) {
    int m;
    do {
        m = kShots[random_.next() % 18];
    } while (m == mode_ && m != 11);
    mode_ = m;
    switch (m) {
        case 11:
            placeTrackside(in);
            break;
        case 12:
            placeTracking(in);
            break;
        case 13:
            placeRoad(in);
            break;
        default:
            break;
    }
    // The game runs a new shot's first update at once (0.02 s).
    switch (m) {
        case 11:
            trackside(in, 0.02f);
            break;
        case 12:
            tracking(in, 0.02f);
            break;
        case 13:
            road(in, 0.02f);
            break;
        case 5:
            bumper(in);
            break;
        default:
            break;
    }
    shotTime_ = 0;
    shotLength_ = 3.0f + 5.0f * random_.unit();
    if (m == 13) shotLength_ = std::min(shotLength_, 3.0f);
    if (m == 11) shotLength_ = 9999.0f;  // it ends itself
    firstShot_ = false;
}

bool TvCamera::wallBetween(const Inputs& in, core::Vec3 a, core::Vec3 b, core::Vec3* hit) const {
    if (!in.walls) return false;
    const float o[3] = {a.x, a.y, a.z}, e[3] = {b.x, b.y, b.z};
    physics::RayHit h;
    if (!in.walls->raycastWalls(o, e, h)) return false;
    if (hit) *hit = {h.point[0], h.point[1], h.point[2]};
    return true;
}

float TvCamera::lift(const Inputs& in, float dt) const {
    // : 500 x dt x how deep the nearest car is inside its radius.
    float m = 0.0f;
    for (const core::Vec3& c : in.others) {
        const float d = length(c - eye_);
        if (d <= kCarRadius) m = std::max(m, 1.0f - d / kCarRadius);
    }
    return 500.0f * dt * m;
}

float TvCamera::autoZoom(float d) const {
    // (2): close in up to 10 m, telephoto (0.1) beyond 20 m.
    const float base = 0.9f;  // 1 - 0.1 x the cars framed (one)
    const float zoom = d < 1000.0f ? base : d <= 2000.0f ? 1.0f - (d - 1000.0f) * 0.001f : 0.1f;
    return std::clamp(zoom, 0.1f, base);
}

void TvCamera::snapLook(core::Vec3 target) {
    lookAngles(eye_, target, pitch_, heading_);
    roll_ = vPitch_ = vHeading_ = vRoll_ = 0.0f;
}

void TvCamera::smoothLook(core::Vec3 target, float dt) {
    // : a proportional pull and a capped momentum: an operator's
    // pan that lags and slightly overshoots.
    float toPitch, toHeading;
    lookAngles(eye_, target, toPitch, toHeading);
    const float e[3] = {wrapPi(toPitch - pitch_), wrapPi(toHeading - heading_), -roll_};
    float* v[3] = {&vPitch_, &vHeading_, &vRoll_};
    float* angle[3] = {&pitch_, &heading_, &roll_};
    const float pull[3] = {6.6667f, 10.0f, 20.0f};
    for (int i = 0; i < 3; ++i) {
        const bool up = i == 2 ? e[i] > 0.0f : e[i] >= 0.0f;
        if (up) {
            if (*v[i] < 0.008f) *v[i] += std::fabs(std::sin(e[i])) * dt * 0.36f;
        } else if (*v[i] > -0.008f) {
            // (The game's slip: pitch's step down comes off all three.)
            const float step = std::fabs(std::sin(e[i])) * dt * 0.36f;
            if (i == 0) {
                for (float* w : v) *w -= step;
            } else {
                *v[i] -= step;
            }
        }
        *angle[i] = wrapPi(*angle[i] + *v[i] * dt * 60.0f + e[i] * pull[i] * dt);
    }
}

void TvCamera::placeTrackside(const Inputs& in) {
    // : a camera beside the line 8 s of travel ahead (80-400 m),
    // 1-3.5 m up, nearer each try while a wall hides the car.
    const core::Vec3 p = carPoint(in);
    float s = 1.0f;
    for (int tries = 0; tries < 11; ++tries) {
        core::Vec3 q = p, a = p, b = p;
        if (in.line) {
            const float l = std::clamp(in.forwardSpeed, 10.0f, 50.0f) * s * 800.0f;
            q = in.line->pointAt(in.lineDistance + l);
            a = in.line->pointAt(in.lineDistance + 0.5f * l);
            b = in.line->pointAt(in.lineDistance + 1.5f * l);
        }
        e8_ = q.y + 100.0f;
        e4_ = random_.unit();
        f0_ = random_.unit() > 0.5f ? 1.0f - e4_ : -e4_;  // crane up to 1 or down to 0
        ec_ = -kPi * 0.5f;
        core::Vec3 e{q.x + (random_.unit() - 0.5f) * 2000.0f, e8_ + 250.0f * e4_,
                     q.z + (random_.unit() - 0.5f) * 2000.0f};
        core::Vec3 hit;
        if (wallBetween(in, q, e, &hit)) e = q + (hit - q) * 0.9f;
        const float mid = (p.y + e.y) * 0.5f;
        if (a.y - mid > 200.0f || b.y - mid > 200.0f) f0_ = 0.1f;  // the road ahead climbs
        e0_ = 1.01f * length(e - p);
        eye_ = e;
        if (!wallBetween(in, e, p) || s <= 0.0f) break;
        s -= 0.1f;
    }
    lens_ = std::clamp(random_.unit(), 0.1f, 0.8f);
    snapLook(lookPoint(in) + core::Vec3{0, 50, 0});
}

void TvCamera::trackside(const Inputs& in, float dt) {
    // : zoom out as the car nears, crane over pi s, pan after it;
    // done once the car is past (or hidden).
    const core::Vec3 car = carPoint(in);
    const float d = length(car - eye_);
    const float target = autoZoom(d);
    const float step = (target - lens_) * dt * 0.05f * 60.0f;
    lens_ = std::fabs(step) > std::fabs(target - lens_) ? target : lens_ + step;
    if (d > e0_ || wallBetween(in, car, eye_)) shotLength_ = std::max(0.0f, 2.0f - shotTime_);
    e8_ += lift(in, dt);
    const float u = e4_ + f0_ * (std::sin(ec_) + 1.0f) * 0.5f;
    eye_.y = e8_ + 250.0f * u;
    ec_ = std::min(ec_ + dt, kPi * 0.5f);
    smoothLook(lookPoint(in) + core::Vec3{0, 50, 0}, dt);
}

void TvCamera::placeTracking(const Inputs& in) {
    //  (on the cut): from 10 or 30 m ahead of or behind the car
    // to another such place.
    random_.seed = counter_ + 1u + uint32_t(int32_t(in.car.m[3]));
    random_.next();
    const auto pickDistance = [this] {
        const float r = random_.unit();
        return r < 0.25f ? 1000.0f : r < 0.5f ? -1000.0f : r < 0.75f ? 3000.0f : -3000.0f;
    };
    e4_ = pickDistance();
    e8_ = pickDistance();
    ec_ = -kPi * 0.5f;
    blend_ = false;
}

void TvCamera::tracking(const Inputs& in, float dt) {
    const core::Vec3 c = carPoint(in);
    const float a = (1.0f - std::sin(ec_)) * 0.5f;
    const float s = a * e4_ + (1.0f - a) * e8_;
    ec_ = std::min(ec_ + dt, kPi * 0.5f);
    core::Vec3 l = c, dir{0, 0, 1};
    if (in.line) {
        l = in.line->pointAt(in.lineDistance + s);
        dir = in.line->directionAt(in.lineDistance + s);
    }
    const core::Vec3 toLine = l - c;
    core::Vec3 e = c + toLine * (std::fabs(s) / (length(toLine) + 1.19e-7f));
    const float near = 1.0f - std::clamp((std::fabs(s) - 1000.0f) / 2000.0f, 0.0f, 1.0f);
    e.x += in.velocity.x * near * 20.0f;  // lead by the velocity when near
    e.z += in.velocity.z * near * 20.0f;
    const float h = std::clamp(200.0f / (std::fabs(s) + 1.0f), 0.0f, 1.0f);
    e.y += std::cos(ec_) * 200.0f + h * 200.0f + 85.0f;  // a hump mid-move
    float ground = e.y;
    if (in.walls && in.walls->groundHeight(e.x, e.z, 1e6f, ground, 2e6f)) e.y = std::max(e.y, ground + 85.0f);
    const float side = (e8_ < 0.0f ? -1.0f : 1.0f) * std::cos(ec_) * 200.0f;  // swing out mid-move
    e.x += dir.z * side;
    e.z -= dir.x * side;
    // Blended 0.85 a frame (taken at 60 a second), not on the cut.
    const float k = blend_ && dt > 0.0f ? std::pow(0.85f, dt * 60.0f) : 0.0f;
    eye_ = eye_ * k + e * (1.0f - k);
    const float r = lift(in, dt);
    eye_ = eye_ + core::Vec3{r, r, r};  // (the game adds it to all three axes)
    if (!blend_) {
        snapLook(lookPoint(in) + core::Vec3{0, 50, 0});
    } else {
        smoothLook(lookPoint(in) + core::Vec3{0, 50, 0}, dt);
    }
    blend_ = true;
    lens_ = 0.7f;
}

void TvCamera::placeRoad(const Inputs& in) {
    // : 10 cm above the road 30 m ahead on the line, facing the
    // car the first time after the finish, else either way.
    const core::Vec3 c = carPoint(in);
    core::Vec3 l = c, dir{0, 0, 1};
    if (in.line) {
        l = in.line->pointAt(in.lineDistance + 3000.0f);
        dir = in.line->directionAt(in.lineDistance + 3000.0f);
    }
    float ground = c.y;
    if (in.walls && !in.walls->groundHeight(l.x, l.z, l.y + 1000.0f, ground, 2e6f)) ground = c.y;
    eye_ = {l.x, ground + 10.0f, l.z};
    const bool towards = firstShot_ || random_.unit() < 0.5f;
    snapLook(towards ? eye_ - dir : eye_ + dir);
    e8_ = ec_ = f0_ = 0.0f;
    lens_ = 1.2f;
}

void TvCamera::road(const Inputs& in, float dt) {
    // A rumble kicked by a car passing close, decaying in about a second.
    const float speed = length(in.velocity);
    for (const core::Vec3& o : in.others) {
        const float d = length(o - eye_);
        if (d > kCarRadius) continue;
        const float a = speed * 0.01f * (1.0f - d / kCarRadius);
        if (a > f0_ * ec_) {
            f0_ = std::clamp(a, 0.0f, 1.0f);
            ec_ = 1.0f;
        }
        if (d <= 0.3f * kCarRadius) black_ = true;  // right over the camera
        break;                                      // the first car near
    }
    roll_ = std::sin(e8_) * f0_ * ec_ * 0.05f;
    pitch_ = 0.3f + 0.25f * std::sin(0.7f * e8_) * f0_ * ec_ * 0.05f;
    e8_ += ec_ * dt * 70.0f;
    ec_ = std::clamp(ec_ * (1.0f - dt), 0.0f, 1.0f);
    lens_ = 1.2f;
}

void TvCamera::bumper(const Inputs& in) {
    // Mode 5: on the car at (0, 40, 130), or looking back from
    // (0, 40, -85) while a car is in its slipstream; the chase camera's zoom.
    const core::Mat4& m = in.car;
    const core::Vec3 local = in.chased ? core::Vec3{0, 40, -85} : core::Vec3{0, 40, 130};
    eye_ = m.transformPoint(local);
    core::Vec3 forward{m.m[2], m.m[6], m.m[10]};
    if (in.chased) forward = forward * -1.0f;
    heading_ = -std::atan2(forward.x, forward.z);
    pitch_ = std::asin(std::clamp(forward.y, -1.0f, 1.0f));
    roll_ = 0.0f;
    lens_ = in.chaseLens;
}

core::Mat4 TvCamera::viewMatrix() const {
    const core::Vec3 forward{-std::sin(heading_) * std::cos(pitch_), std::sin(pitch_),
                             std::cos(heading_) * std::cos(pitch_)};
    return core::Mat4::lookAt(eye_, eye_ + forward * 100.0f, {0, 1, 0});
}

} // namespace game
