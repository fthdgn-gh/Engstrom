#include "game/race/route_line.h"

#include <algorithm>
#include <cmath>

namespace game {

namespace {

float planDistance2(core::Vec3 a, core::Vec3 b) {
    const float dx = a.x - b.x, dz = a.z - b.z;
    return dx * dx + dz * dz;
}

// A centripetal Catmull-Rom curve from p1 to p2 (Barry and Goldman's form),
// at u in 0..1. It passes through the points without overshooting, however
// unevenly they are spaced.
core::Vec3 catmullRom(core::Vec3 p0, core::Vec3 p1, core::Vec3 p2, core::Vec3 p3, float u) {
    const auto knot = [](core::Vec3 a, core::Vec3 b) {
        return std::max(std::sqrt(std::sqrt(core::dot(b - a, b - a))), 1e-3f);  // |b - a|^0.5
    };
    const float t1 = knot(p0, p1), t2 = t1 + knot(p1, p2), t3 = t2 + knot(p2, p3);
    const float t = t1 + (t2 - t1) * u;
    const auto lerp = [](core::Vec3 a, core::Vec3 b, float ta, float tb, float tt) {
        return a * ((tb - tt) / (tb - ta)) + b * ((tt - ta) / (tb - ta));
    };
    const core::Vec3 a1 = lerp(p0, p1, 0.0f, t1, t), a2 = lerp(p1, p2, t1, t2, t), a3 = lerp(p2, p3, t2, t3, t);
    const core::Vec3 b1 = lerp(a1, a2, 0.0f, t2, t), b2 = lerp(a2, a3, t1, t3, t);
    return lerp(b1, b2, t1, t2, t);
}

constexpr float kSampleSpacing = 500.0f;  // cm between points of the resampled curve

} // namespace

RouteLine::RouteLine(const assets::RouteSpline& route, const std::string& spline) {
    auto it = route.splines.find(spline);
    for (const char* fallback : {"FAST", "CENTRE"}) {
        if (it == route.splines.end()) it = route.splines.find(fallback);
    }
    if (it == route.splines.end() && !route.splines.empty()) it = route.splines.begin();
    if (it == route.splines.end()) return;
    std::vector<core::Vec3> knots;
    for (const auto& p : it->second) knots.push_back({p.position[0], p.position[1], p.position[2]});
    if (knots.size() < 2) return;

    // The file's points can be 100 m apart: straight chords between them
    // would cut through the walls at bends. The port draws a smooth curve
    // through them (how the game interpolates is not decoded).
    const size_t n = knots.size();
    const auto at = [&](size_t i, int offset) { return knots[size_t((int(i) + offset + int(n)) % int(n))]; };
    for (size_t i = 0; i < n; ++i) {
        knotIndex_.push_back(int(points_.size()));
        const core::Vec3 d = at(i, 1) - at(i, 0);
        const int pieces = std::max(1, int(std::ceil(std::sqrt(core::dot(d, d)) / kSampleSpacing)));
        for (int k = 0; k < pieces; ++k) {
            points_.push_back(catmullRom(at(i, -1), at(i, 0), at(i, 1), at(i, 2), float(k) / float(pieces)));
        }
    }
    distances_.push_back(0.0f);
    const size_t segments = closed_ ? points_.size() : points_.size() - 1;
    for (size_t i = 0; i < segments; ++i) {
        const core::Vec3 d = points_[(i + 1) % points_.size()] - points_[i];
        length_ += std::sqrt(core::dot(d, d));
        distances_.push_back(length_);
    }
}

float RouteLine::wrap(float distance) const {
    if (!closed_) return std::clamp(distance, 0.0f, length_);
    distance = std::fmod(distance, length_);
    return distance < 0.0f ? distance + length_ : distance;
}

int RouteLine::segmentAt(float distance) const {
    const auto it = std::upper_bound(distances_.begin(), distances_.end(), distance);
    const int segment = int(it - distances_.begin()) - 1;
    return std::clamp(segment, 0, int(distances_.size()) - 2);
}

float RouteLine::distanceOfPoint(int i) const {
    if (knotIndex_.empty()) return 0.0f;
    return distances_[size_t(knotIndex_[size_t(std::clamp(i, 0, int(knotIndex_.size()) - 1))])];
}

core::Vec3 RouteLine::pointAt(float distance) const {
    if (empty()) return {};
    distance = wrap(distance);
    const int s = segmentAt(distance);
    const core::Vec3 a = points_[size_t(s)], b = points_[size_t(s + 1) % points_.size()];
    const float span = distances_[size_t(s + 1)] - distances_[size_t(s)];
    const float t = span > 0.0f ? (distance - distances_[size_t(s)]) / span : 0.0f;
    return a + (b - a) * t;
}

core::Vec3 RouteLine::directionAt(float distance) const {
    if (empty()) return {0, 0, 1};
    const int s = segmentAt(wrap(distance));
    core::Vec3 d = points_[size_t(s + 1) % points_.size()] - points_[size_t(s)];
    d.y = 0.0f;
    return core::normalize(d);
}

float RouteLine::project(core::Vec3 p, int& hint, core::Vec3 heading) const {
    if (empty()) return 0.0f;
    const int segments = int(distances_.size()) - 1;
    int from = 0, to = segments - 1;
    if (hint >= 0) {  // near the last answer: a car moves a few segments a step at most
        from = hint - 8;
        to = hint + 8;
    }
    float best = 1e30f, bestDistance = 0.0f;
    int bestSegment = 0;
    for (int i = from; i <= to; ++i) {
        int s = i;
        if (closed_) {
            s = ((i % segments) + segments) % segments;
        } else if (s < 0 || s >= segments) {
            continue;
        }
        const core::Vec3 a = points_[size_t(s)], b = points_[size_t(s + 1) % points_.size()];
        const float abx = b.x - a.x, abz = b.z - a.z;
        const float len2 = abx * abx + abz * abz;
        if ((heading.x != 0.0f || heading.z != 0.0f) && abx * heading.x + abz * heading.z < 0.5f * std::sqrt(len2)) {
            continue;
        }
        float t = len2 > 0.0f ? ((p.x - a.x) * abx + (p.z - a.z) * abz) / len2 : 0.0f;
        t = std::clamp(t, 0.0f, 1.0f);
        const core::Vec3 q = a + (b - a) * t;
        const float d2 = planDistance2(p, q);
        if (d2 < best) {
            best = d2;
            bestSegment = s;
            bestDistance = distances_[size_t(s)] + t * (distances_[size_t(s + 1)] - distances_[size_t(s)]);
        }
    }
    hint = bestSegment;
    return bestDistance;
}

void RouteProgress::reset(const RouteLine& line, core::Vec3 position, core::Vec3 heading) {
    hint_ = -1;
    lineDistance_ = line.project(position, hint_, heading);
    // On a circuit the grid sits just behind the start: count it as negative.
    distance_ = line.closed() && lineDistance_ > line.length() * 0.5f ? lineDistance_ - line.length() : lineDistance_;
}

void RouteProgress::update(const RouteLine& line, core::Vec3 position) {
    const float now = line.project(position, hint_);
    float delta = now - lineDistance_;
    if (line.closed()) {  // across the start line
        if (delta > line.length() * 0.5f) delta -= line.length();
        if (delta < -line.length() * 0.5f) delta += line.length();
    }
    distance_ += delta;
    lineDistance_ = now;
}

} // namespace game
