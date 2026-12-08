#include "play/touch_icons.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>

namespace play {

namespace {

// Shapes in a unit square (x right, y down): a distance, negative inside.
struct P {
    float x, y;
};
using Shape = std::function<float(P)>;

constexpr float kPi = 3.14159265f;

float length(float x, float y) {
    return std::sqrt(x * x + y * y);
}

Shape circle(P c, float r) {
    return [=](P p) { return length(p.x - c.x, p.y - c.y) - r; };
}

Shape box(P c, P half, float round) {
    return [=](P p) {
        const float qx = std::fabs(p.x - c.x) - half.x + round, qy = std::fabs(p.y - c.y) - half.y + round;
        return length(std::max(qx, 0.0f), std::max(qy, 0.0f)) + std::min(std::max(qx, qy), 0.0f) - round;
    };
}

Shape capsule(P a, P b, float r) {
    return [=](P p) {
        const float px = p.x - a.x, py = p.y - a.y, bx = b.x - a.x, by = b.y - a.y;
        const float h = std::clamp((px * bx + py * by) / (bx * bx + by * by), 0.0f, 1.0f);
        return length(px - bx * h, py - by * h) - r;
    };
}

// A simple polygon (its corners in order), rounded by `round`.
Shape polygon(std::vector<P> v, float round = 0.0f) {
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

Shape ring(P c, float r, float width) {
    return [=](P p) { return std::fabs(length(p.x - c.x, p.y - c.y) - r) - width * 0.5f; };
}

Shape join(std::vector<Shape> parts) {
    return [=](P p) {
        float d = 1e9f;
        for (const Shape& s : parts) d = std::min(d, s(p));
        return d;
    };
}

Shape cut(Shape from, Shape hole) {
    return [=](P p) { return std::max(from(p), -hole(p)); };
}

// Seen from the driver's seat: the pedal's plate with its grip ridges.
Shape pedal(float halfWidth, float top, float bottom) {
    const Shape plate = polygon({{0.5f - halfWidth * 0.82f, top},
                                 {0.5f + halfWidth * 0.82f, top},
                                 {0.5f + halfWidth, bottom},
                                 {0.5f - halfWidth, bottom}},
                                0.05f);
    std::vector<Shape> ridges;
    const int n = 4;
    for (int i = 0; i < n; ++i) {
        const float y = top + (bottom - top) * (float(i) + 0.75f) / (float(n) + 0.5f);
        const float w = halfWidth * 0.55f;
        ridges.push_back(capsule({0.5f - w, y}, {0.5f + w, y}, 0.022f));
    }
    return cut(plate, join(ridges));
}

Shape arrow(bool up) {
    const auto at = [up](float x, float y) { return P{x, up ? y : 1.0f - y}; };
    return polygon({at(0.5f, 0.1f), at(0.88f, 0.52f), at(0.65f, 0.52f), at(0.65f, 0.9f), at(0.35f, 0.9f),
                    at(0.35f, 0.52f), at(0.12f, 0.52f)},
                   0.03f);
}

Shape side(bool right) {
    const auto at = [right](float x, float y) { return P{right ? x : 1.0f - x, y}; };
    return polygon({at(0.22f, 0.14f), at(0.84f, 0.5f), at(0.22f, 0.86f)}, 0.05f);
}

const std::map<std::string, Shape>& shapes() {
    static const std::map<std::string, Shape> all = [] {
        std::map<std::string, Shape> m;
        m["gas"] = pedal(0.26f, 0.06f, 0.94f);
        m["brake"] = join({pedal(0.34f, 0.22f, 0.9f), capsule({0.5f, 0.06f}, {0.5f, 0.24f}, 0.05f)});
        // The lever, its release button at the tip, its foot.
        m["handbrake"] = join({cut(join({capsule({0.27f, 0.8f}, {0.7f, 0.24f}, 0.085f), circle({0.74f, 0.19f}, 0.11f)}),
                                   circle({0.74f, 0.19f}, 0.05f)),
                               box({0.3f, 0.86f}, {0.22f, 0.07f}, 0.04f)});
        // The bottle: its body, neck and valve; a band where the label is.
        m["nitro"] = join({cut(box({0.5f, 0.6f}, {0.2f, 0.34f}, 0.18f), box({0.5f, 0.6f}, {0.25f, 0.025f}, 0.0f)),
                           box({0.5f, 0.21f}, {0.07f, 0.08f}, 0.02f), box({0.5f, 0.1f}, {0.17f, 0.04f}, 0.03f)});
        m["gear-up"] = arrow(true);
        m["gear-down"] = arrow(false);
        m["left"] = side(false);
        m["right"] = side(true);
        m["pause"] = join({box({0.35f, 0.5f}, {0.09f, 0.32f}, 0.04f), box({0.65f, 0.5f}, {0.09f, 0.32f}, 0.04f)});
        // A turning arrow round: the ring open at the top right, its head there.
        {
            const P c{0.5f, 0.54f};
            const Shape open = [=](P p) {
                const float a = std::atan2(p.y - c.y, p.x - c.x) * 180.0f / kPi;  // 0 right, -90 up
                const float d = ring(c, 0.3f, 0.09f)(p);
                return a > -80.0f && a < -5.0f ? std::max(d, 0.02f) : d;
            };
            const float a = -5.0f * kPi / 180.0f;
            const P end{c.x + 0.3f * std::cos(a), c.y + 0.3f * std::sin(a)};
            m["reset"] = join(
                {open, polygon({{end.x - 0.16f, end.y - 0.02f}, {end.x + 0.16f, end.y - 0.02f}, {end.x, end.y + 0.17f}},
                               0.02f)});
        }
        // A camera: its body, viewfinder and lens.
        m["view"] =
            join({cut(join({box({0.5f, 0.58f}, {0.4f, 0.26f}, 0.07f), box({0.36f, 0.3f}, {0.12f, 0.06f}, 0.03f)}),
                      circle({0.5f, 0.58f}, 0.17f)),
                  circle({0.5f, 0.58f}, 0.09f)});
        // A rear-view mirror on its stem.
        m["rear"] = join({cut(box({0.5f, 0.45f}, {0.44f, 0.18f}, 0.15f), box({0.5f, 0.45f}, {0.35f, 0.1f}, 0.09f)),
                          capsule({0.5f, 0.62f}, {0.5f, 0.86f}, 0.045f)});
        // The steering wheel: its rim, hub and three spokes.
        {
            const P c{0.5f, 0.5f};
            m["wheel"] = join({ring(c, 0.36f, 0.09f), circle(c, 0.1f), capsule(c, {0.14f, 0.5f}, 0.04f),
                               capsule(c, {0.86f, 0.5f}, 0.04f), capsule(c, {0.5f, 0.86f}, 0.045f)});
        }
        // A tyre (its tread notched) for the burnout.
        {
            const P c{0.5f, 0.5f};
            std::vector<Shape> notches;
            for (int i = 0; i < 12; ++i) {
                const float a = float(i) / 12.0f * 2.0f * kPi;
                const P o{c.x + 0.4f * std::cos(a), c.y + 0.4f * std::sin(a)};
                notches.push_back(circle(o, 0.045f));
            }
            m["burnout"] = join({cut(ring(c, 0.31f, 0.18f), join(notches)), circle(c, 0.08f)});
        }
        return m;
    }();
    return all;
}

} // namespace

const std::vector<std::string>& touchIconNames() {
    static const std::vector<std::string> names = [] {
        std::vector<std::string> out;
        for (const auto& [name, shape] : shapes()) out.push_back(name);
        return out;
    }();
    return names;
}

std::vector<uint8_t> touchIcon(const std::string& icon, int size) {
    const auto it = shapes().find(icon);
    if (it == shapes().end() || size <= 0) return {};
    std::vector<uint8_t> out(size_t(size) * size_t(size) * 4);
    // White inside, a dark edge 4 % of the size round it; the distances
    // in pixels make the edges smooth.
    const float scale = float(size), edge = 0.04f * float(size);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const float d = it->second({(float(x) + 0.5f) / scale, (float(y) + 0.5f) / scale}) * scale;
            const float fill = std::clamp(0.5f - d, 0.0f, 1.0f);
            const float rim = std::clamp(0.5f - (d - edge), 0.0f, 1.0f) * 0.6f;
            const float a = fill + rim * (1.0f - fill);
            const float grey = a > 0.0f ? fill / a : 0.0f;
            uint8_t* px = &out[(size_t(y) * size_t(size) + size_t(x)) * 4];
            px[0] = px[1] = px[2] = uint8_t(std::lround(grey * 255.0f));
            px[3] = uint8_t(std::lround(a * 255.0f));
        }
    }
    return out;
}

} // namespace play
