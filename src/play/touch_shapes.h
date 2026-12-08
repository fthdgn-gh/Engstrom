#pragma once

// The touch keys' shapes (play/touch_icons, play/touch_looks): signed
// distances (negative inside) of points x right, y down, in any unit (a
// unit square for the pictures, pixels for the keys' plates).

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

namespace play::touch_shapes {

struct P {
    float x, y;
};
using Shape = std::function<float(P)>;

constexpr float kPi = 3.14159265f;

inline float length(float x, float y) {
    return std::sqrt(x * x + y * y);
}

inline Shape circle(P c, float r) {
    return [=](P p) { return length(p.x - c.x, p.y - c.y) - r; };
}

inline Shape box(P c, P half, float round) {
    return [=](P p) {
        const float qx = std::fabs(p.x - c.x) - half.x + round, qy = std::fabs(p.y - c.y) - half.y + round;
        return length(std::max(qx, 0.0f), std::max(qy, 0.0f)) + std::min(std::max(qx, qy), 0.0f) - round;
    };
}

inline Shape capsule(P a, P b, float r) {
    return [=](P p) {
        const float px = p.x - a.x, py = p.y - a.y, bx = b.x - a.x, by = b.y - a.y;
        const float h = std::clamp((px * bx + py * by) / (bx * bx + by * by), 0.0f, 1.0f);
        return length(px - bx * h, py - by * h) - r;
    };
}

// A simple polygon (its corners in order), rounded by `round`.
inline Shape polygon(std::vector<P> v, float round = 0.0f) {
    return [=](P p) {
        float d = (p.x - v[0].x) * (p.x - v[0].x) + (p.y - v[0].y) * (p.y - v[0].y);
        float s = 1.0f;
        for (size_t i = 0, j = v.size() - 1; i < v.size(); j = i, ++i) {
            const float ex = v[j].x - v[i].x, ey = v[j].y - v[i].y;
            const float wx = p.x - v[i].x, wy = p.y - v[i].y;
            const float h = std::clamp((wx * ex + wy * ey) / (ex * ex + ey * ey), 0.0f, 1.0f);
            const float bx = wx - ex * h, by = wy - ey * h;
            d = std::min(d, bx * bx + by * by);
            const bool c1 = p.y >= v[i].y, c2 = p.y<v[j].y, c3 = ex * wy> ey * wx;
            if ((c1 && c2 && c3) || (!c1 && !c2 && !c3)) s = -s;
        }
        return s * std::sqrt(d) - round;
    };
}

inline Shape ring(P c, float r, float width) {
    return [=](P p) { return std::fabs(length(p.x - c.x, p.y - c.y) - r) - width * 0.5f; };
}

inline Shape join(std::vector<Shape> parts) {
    return [=](P p) {
        float d = 1e9f;
        for (const Shape& s : parts) d = std::min(d, s(p));
        return d;
    };
}

inline Shape cut(Shape from, Shape hole) {
    return [=](P p) { return std::max(from(p), -hole(p)); };
}

} // namespace play::touch_shapes
